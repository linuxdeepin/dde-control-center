// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sq_helper_types.h"
#include "ime_utils.h"
#include "dbus_service.h"
#include "securityquestionverificationdialog.h"
#include "passwordresetdialog.h"

#include <DGuiApplicationHelper>
#include <DPlatformTheme>

#include <QApplication>
#include <QCommandLineOption>
#include <QFont>
#include <QCommandLineParser>
#include <QDBusMetaType>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSettings>
#include <QTextStream>
#include <QTranslator>
#include <QUrl>

#include <unistd.h>

DCORE_USE_NAMESPACE
DGUI_USE_NAMESPACE

namespace {

struct SkinTheme {
    DGuiApplicationHelper::ColorType themeType = DGuiApplicationHelper::UnknownType;
    QColor activeColor;
};

QString normalizeBackgroundPath(const QString &value)
{
    if (value.isEmpty())
        return QString();
    const QUrl url(value);
    return QDir::cleanPath(url.isLocalFile() ? url.toLocalFile() : value);
}

SkinTheme resolveLoginSkinTheme(const QString &userName)
{
    SkinTheme result;
    if (userName.isEmpty() || userName.contains(QLatin1Char('/'))
        || userName.contains(QStringLiteral(".."))) {
        return result;
    }

    QSettings userSettings(QStringLiteral("/var/lib/AccountsService/deepin/users/%1").arg(userName),
                           QSettings::IniFormat);
    const QString greeterBackground = userSettings.value(QStringLiteral("User/GreeterBackground")).toString();
    if (greeterBackground.isEmpty())
        return result;

    const QString targetBackground = normalizeBackgroundPath(greeterBackground);
    const QDir themesDir(QStringLiteral("/usr/share/deepin-themes"));
    const QStringList themeIds = themesDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &themeId : themeIds) {
        QSettings themeSettings(themesDir.filePath(themeId + QStringLiteral("/index.theme")),
                                QSettings::IniFormat);
        const QString darkBackground = normalizeBackgroundPath(
                themeSettings.value(QStringLiteral("DarkTheme/LockBackground")).toString());
        if (!darkBackground.isEmpty() && darkBackground == targetBackground) {
            result.themeType = DGuiApplicationHelper::DarkType;
            const QColor color(themeSettings.value(QStringLiteral("DarkTheme/ActiveColor")).toString());
            if (color.isValid())
                result.activeColor = color;
            return result;
        }
        const QString lightBackground = normalizeBackgroundPath(
                themeSettings.value(QStringLiteral("DefaultTheme/LockBackground")).toString());
        if (!lightBackground.isEmpty() && lightBackground == targetBackground) {
            result.themeType = DGuiApplicationHelper::LightType;
            const QColor color(themeSettings.value(QStringLiteral("DefaultTheme/ActiveColor")).toString());
            if (color.isValid())
                result.activeColor = color;
            return result;
        }
    }
    return result;
}

}

int main(int argc, char *argv[])
{
    InputMethodBackend backend = detectInputMethodBackend();

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    // 解决Qt在Retina屏幕上图片模糊问题（需要在 QApplication 创建之前设置）
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif

    DGuiApplicationHelper::setAttribute(DGuiApplicationHelper::DontSaveApplicationTheme, true);

    qDBusRegisterMetaType<QMap<int, QString>>();

    qInfo() << "[SQ-Helper] IME env vars:"
            << "QT_IM_MODULE:" << qEnvironmentVariable("QT_IM_MODULE")
            << "GTK_IM_MODULE:" << qEnvironmentVariable("GTK_IM_MODULE")
            << "XMODIFIERS:" << qEnvironmentVariable("XMODIFIERS")
            << "INPUT_METHOD:" << qEnvironmentVariable("INPUT_METHOD")
            << "DBUS_SESSION_BUS_ADDRESS:" << qEnvironmentVariable("DBUS_SESSION_BUS_ADDRESS");
    qInfo() << "[SQ-Helper] Backend detected:"
            << "name:" << backend.envName
            << "executable:" << backend.executable
            << "remoteCommand:" << backend.remoteCommand;

    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(true);
    app.setOrganizationName(QStringLiteral("deepin"));
    app.setApplicationName(QStringLiteral("dde-security-question-helper"));

    // stdout 仅用于向 dde-session-shell 输出最终 JSON，不注册 console appender
    QInputMethod *inputMethod = QGuiApplication::inputMethod();
    qInfo() << "[SQ-Helper] Qt input method available:" << (inputMethod != nullptr);
    if (inputMethod) {
        qInfo() << "[SQ-Helper] Qt input method visible:" << inputMethod->isVisible()
                << "locale:" << inputMethod->locale();
    }

    const QString fcitxStateBeforeDialog = readRemoteState(backend);
    qInfo() << "[SQ-Helper] fcitx-remote state after QApplication created:" << fcitxStateBeforeDialog;

    QTranslator translator;
    const bool translatorLoaded = translator.load(
            QStringLiteral(TRANSLATE_READ_DIR "/dde-control-center_") + QLocale::system().name());
    if (translatorLoaded) {
        app.installTranslator(&translator);
    } else {
        qWarning() << "[SQ-Helper] Failed to load translation for locale:" << QLocale::system().name();
    }

    QCommandLineParser parser;
    QCommandLineOption payloadStdinOption(QStringList() << QStringLiteral("payload-stdin"),
                                           QStringLiteral("read payload from standard input"));
    parser.addOption(payloadStdinOption);
    parser.process(app);

    if (!parser.isSet(payloadStdinOption)) {
        qCritical() << "Missing --payload-stdin option";
        return 1;
    }

    constexpr qint64 maxPayloadSize = 64 * 1024;
    QByteArray payloadData;
    char buffer[4096];
    ssize_t bytesRead = 0;
    while ((bytesRead = ::read(STDIN_FILENO, buffer, sizeof(buffer))) > 0) {
        payloadData.append(buffer, bytesRead);
        if (payloadData.size() > maxPayloadSize) {
            qCritical() << "Payload too large";
            return 1;
        }
    }
    if (bytesRead < 0) {
        qCritical() << "Failed to read payload from stdin";
        return 1;
    }

    QJsonParseError parseError;
    const QJsonDocument payloadDoc = QJsonDocument::fromJson(payloadData, &parseError);
    if (parseError.error != QJsonParseError::NoError || !payloadDoc.isObject()) {
        qCritical() << "Invalid payload for security question helper" << parseError.errorString();
        return 1;
    }

    const QJsonObject payload = payloadDoc.object();
    const bool isLock = payload.value(QStringLiteral("isLock")).toBool();

    // 登录场景下 greeter 默认 9pt 字体偏小，锁屏场景已有正确的 10.5pt 字体
    if (!isLock) {
        QFont appFont;
        appFont.setFamily(QStringLiteral("Noto Sans CJK SC"));
        appFont.setPointSize(10.5);
        appFont.setWeight(QFont::Normal);
        app.setFont(appFont);
    }

    bool isLocked = payload.value(QStringLiteral("locked")).toBool(false);
    const QString unlockTimeStr = payload.value(QStringLiteral("unlockTime")).toString();
    const int uid = payload.value(QStringLiteral("uid")).toInt(-1);
    const QString userName = payload.value(QStringLiteral("userName")).toString();
    const QString fullName = payload.value(QStringLiteral("fullName")).toString();

    qInfo() << "[SQ-Helper] payload parsed:"
            << "isLock:" << isLock
            << "locked:" << isLocked
            << "unlockTime:" << unlockTimeStr
            << "uid:" << uid
            << "userName:" << userName;

    const QString userDbusPath = QStringLiteral("/org/deepin/dde/Accounts1/User%1").arg(uid);

    QString effectiveUnlockTime = unlockTimeStr;
    if (!isLocked) {
        SqLimitsInfo limitsInfo = querySqLimits(userDbusPath);
        if (limitsInfo.maxTries - limitsInfo.numFailures <= 0 && limitsInfo.locked) {
            isLocked = true;
            effectiveUnlockTime = limitsInfo.unlockTime;
        }
    }

    const QJsonArray questionArray = payload.value(QStringLiteral("questions")).toArray();

    DGuiApplicationHelper *applicationHelper = DGuiApplicationHelper::instance();
    SkinTheme loginSkinTheme;
    if (!isLock)
        loginSkinTheme = resolveLoginSkinTheme(userName);
    const bool useLoginSkinTheme = !isLock
            && loginSkinTheme.themeType != DGuiApplicationHelper::UnknownType;

    DGuiApplicationHelper::ColorType appliedThemeType = DGuiApplicationHelper::UnknownType;
    QColor appliedActiveColor;
    const auto applyPalette = [applicationHelper, &appliedThemeType, &appliedActiveColor](
                                      DGuiApplicationHelper::ColorType themeType, const QColor &activeColor) {
        if (themeType == DGuiApplicationHelper::UnknownType)
            return;
        if (themeType == appliedThemeType && activeColor == appliedActiveColor)
            return;
        appliedThemeType = themeType;
        appliedActiveColor = activeColor;
        applicationHelper->setPaletteType(themeType);
        DPalette palette = applicationHelper->applicationPalette(themeType);
        if (activeColor.isValid())
            palette.setColor(QPalette::Highlight, activeColor);
        applicationHelper->setApplicationPalette(palette);
    };

    const auto applyCurrentTheme = [applicationHelper, applyPalette, useLoginSkinTheme, loginSkinTheme]() {
        if (useLoginSkinTheme) {
            applyPalette(loginSkinTheme.themeType, loginSkinTheme.activeColor);
        } else {
            const QColor systemActiveColor = applicationHelper->systemTheme()->activeColor();
            applyPalette(applicationHelper->themeType(), systemActiveColor);
        }
    };

    applyCurrentTheme();
    QObject::connect(applicationHelper, &DGuiApplicationHelper::themeTypeChanged, &app,
                     [applyCurrentTheme](DGuiApplicationHelper::ColorType) { applyCurrentTheme(); });
    QObject::connect(applicationHelper->systemTheme(), &DPlatformTheme::activeColorChanged, &app,
                     [applyCurrentTheme](const QColor &) { applyCurrentTheme(); });
    QObject::connect(applicationHelper->systemTheme(), &DPlatformTheme::darkActiveColorChanged, &app,
                     [applyCurrentTheme](const QColor &) { applyCurrentTheme(); });

    SecurityQuestionVerificationDialog verificationDlg(questionArray, isLock, effectiveUnlockTime);

    qInfo() << "[SQ-Helper] Dialog shown, platform:" << QGuiApplication::platformName()
            << "isLock:" << isLock;

    // 在 dialog 外部处理提交，避免 dialog 内同步校验导致焦点异常
    QObject::connect(&verificationDlg, &SecurityQuestionVerificationDialog::answersSubmitted, &app,
                     [&verificationDlg, userDbusPath, uid, userName, fullName, isLock]() {
        ResetContext ctx;
        ctx.uid = QString::number(uid);
        ctx.userName = userName;
        ctx.fullName = fullName;
        ctx.dbusObjectPath = userDbusPath;
        ctx.verifiedAnswers = verificationDlg.collectAnswers();
        ctx.isLock = isLock;

        qInfo() << "[SQ-Helper] Calling verifySecretQuestions";
        bool verified = verifySecretQuestions(ctx);
        qInfo() << "[SQ-Helper] verifySecretQuestions returned:" << verified;

        if (verified) {
            verificationDlg.accept();
        } else {
            qWarning() << "[SQ-Helper] Verification failed";
            verificationDlg.clearInputs();

            SqLimitsInfo limitsInfo = querySqLimits(userDbusPath);
            int remaining = limitsInfo.maxTries - limitsInfo.numFailures;

            if (limitsInfo.locked && !limitsInfo.unlockTime.isEmpty()) {
                verificationDlg.setLocked(limitsInfo.unlockTime);
            } else if (remaining <= 0) {
                verificationDlg.showError(SecurityQuestionVerificationDialog::tr("Too many failed attempts. Please try again later."));
            } else {
                verificationDlg.updateRemainingAttempts(remaining);
                verificationDlg.showError(SecurityQuestionVerificationDialog::tr("One or more answers are incorrect. You can try %n more times.", nullptr, remaining));
            }
        }
    });

    const int result = verificationDlg.exec();
    qInfo() << "[SQ-Helper] Security question dialog result:" << result;

    QJsonObject output;
    if (result == QDialog::Accepted) {
        ResetContext ctx;
        ctx.uid = QString::number(uid);
        ctx.userName = userName;
        ctx.fullName = fullName;
        ctx.dbusObjectPath = userDbusPath;
        ctx.verifiedAnswers = verificationDlg.collectAnswers();
        ctx.isLock = isLock;

        PasswordResetDialog passwordDlg(ctx);
        qInfo() << "[SQ-Helper] Calling showPasswordResetDialog";
        const int pwdResult = passwordDlg.exec();
        qInfo() << "[SQ-Helper] Password reset dialog result:" << pwdResult;

        if (pwdResult == QDialog::Accepted) {
            output = {
                { QStringLiteral("accepted"), true },
                { QStringLiteral("verified"), true },
                { QStringLiteral("passwordChanged"), true }
            };
        } else {
            invalidateSession(ctx);
            output = {
                { QStringLiteral("accepted"), false }
            };
        }
    } else {
        output = {
            { QStringLiteral("accepted"), false }
        };
    }

    QTextStream(stdout) << QString::fromUtf8(QJsonDocument(output).toJson(QJsonDocument::Compact));
    qInfo() << "[SQ-Helper] Final remote state:" << readRemoteState(backend);
    return 0;
}
