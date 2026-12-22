// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "passwordresetdialog.h"
#include "ime_utils.h"
#include "dbus_service.h"

#include <DFontSizeManager>
#include <DGuiApplicationHelper>
#include <DPlatformWindowHandle>
#include <DLineEdit>
#include <DPasswordEdit>

#include <QApplication>
#include <QDBusInterface>
#include <QDBusReply>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPalette>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>

#include "pwqualitymanager.h"

DGUI_USE_NAMESPACE

PasswordResetDialog::PasswordResetDialog(const ResetContext &ctx, QWidget *parent)
    : DDialog(parent)
    , m_ctx(ctx)
{
    initUI();
}

void PasswordResetDialog::initUI()
{
    setAttribute(Qt::WA_ShowWithoutActivating, false);
    setAttribute(Qt::WA_InputMethodEnabled, true);
    setFocusPolicy(Qt::StrongFocus);

    // 锁屏/登录界面本身是置顶全屏窗口，X11 下通过 X11BypassWindowManagerHint 保持顶层。
    // 注意：不要同时设置 Qt::WindowStaysOnTopHint，在 greeter 的 DXCB/X11 环境下
    // 会导致内容子窗口不创建，整个对话框显示为灰色空白；Wayland 下使用 onScreenDisplay。
    const bool isWayland = QGuiApplication::platformName().contains(QStringLiteral("wayland"), Qt::CaseInsensitive);
    Qt::WindowFlags flags = windowFlags();
    if (isWayland) {
        flags |= Qt::WindowStaysOnTopHint;
    } else {
        flags |= Qt::X11BypassWindowManagerHint;
    }
    setWindowFlags(flags);

    winId();
    if (QWindow *window = windowHandle()) {
        if (QGuiApplication::platformName().contains(QStringLiteral("wayland"), Qt::CaseInsensitive)) {
            window->setProperty("_d_dwayland_window-type", "onScreenDisplay");
        }
    }

    auto *platformHandle = new DPlatformWindowHandle(this, this);
    platformHandle->setWindowRadius(12);
    // 禁用 DXCB 默认半透明边框，避免 greeter 深色皮肤下出现白色描边
    platformHandle->setBorderWidth(0);

    setWindowIcon(QIcon::fromTheme(QStringLiteral("dialog-warning")));
    setIcon(QIcon::fromTheme(QStringLiteral("dialog-warning")));
    // DDialog 的标题栏标题通过 DTitlebar 同步到父窗口的 windowTitle；
    // 直接调用 QWidget::setWindowTitle 会触发 DTK 的信号递归，导致栈溢出。
    setTitle(QString());
    setModal(true);
    setWindowModality(Qt::ApplicationModal);
    setOnButtonClickedClose(false);
    setCloseButtonVisible(true);
    setSpacing(0);
    setContentLayoutContentsMargins(QMargins(10, 0, 10, 0));
    setFixedWidth(460);

    QWidget *contentWidget = new QWidget(this);
    contentWidget->setAttribute(Qt::WA_InputMethodEnabled, true);
    contentWidget->setFocusPolicy(Qt::StrongFocus);
    QVBoxLayout *mainLayout = new QVBoxLayout(contentWidget);
    mainLayout->setSpacing(0);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setAlignment(Qt::AlignTop);

    QLabel *titleLabel = new QLabel(tr("Reset Password"), contentWidget);
    titleLabel->setAlignment(Qt::AlignCenter);
    DFontSizeManager::instance()->bind(titleLabel, DFontSizeManager::T5, QFont::DemiBold);
    mainLayout->addWidget(titleLabel);
    mainLayout->addSpacing(8);

    QLabel *subtitleLabel = new QLabel(
        tr("Resetting the password will clear the data stored in the keyring."), contentWidget);
    subtitleLabel->setAlignment(Qt::AlignCenter);
    subtitleLabel->setWordWrap(true);
    DFontSizeManager::instance()->bind(subtitleLabel, DFontSizeManager::T8);
    mainLayout->addWidget(subtitleLabel);
    mainLayout->addSpacing(16);

    QVBoxLayout *fieldsLayout = new QVBoxLayout;
    fieldsLayout->setContentsMargins(10, 0, 10, 0);
    fieldsLayout->setSpacing(10);

    m_passwordEdit = new DPasswordEdit(contentWidget);
    m_passwordEdit->setObjectName("PasswordResetDialog_PasswordEdit");
    m_passwordEdit->setFixedHeight(32);
    m_passwordEdit->setPlaceholderText(tr("New password"));
    m_passwordEdit->setEchoButtonIsVisible(true);
    m_passwordEdit->setCopyEnabled(false);
    m_passwordEdit->setCutEnabled(false);
    m_passwordEdit->lineEdit()->setContextMenuPolicy(Qt::NoContextMenu);
    m_passwordEdit->lineEdit()->setInputMethodHints(
        Qt::ImhLatinOnly | Qt::ImhHiddenText | Qt::ImhNoPredictiveText | Qt::ImhNoAutoUppercase);
    DFontSizeManager::instance()->bind(m_passwordEdit, DFontSizeManager::T7);
    fieldsLayout->addWidget(m_passwordEdit);

    m_repeatEdit = new DPasswordEdit(contentWidget);
    m_repeatEdit->setObjectName("PasswordResetDialog_RepeatEdit");
    m_repeatEdit->setFixedHeight(32);
    m_repeatEdit->setPlaceholderText(tr("Repeat Password"));
    m_repeatEdit->setEchoButtonIsVisible(true);
    m_repeatEdit->setCopyEnabled(false);
    m_repeatEdit->setCutEnabled(false);
    m_repeatEdit->lineEdit()->setContextMenuPolicy(Qt::NoContextMenu);
    m_repeatEdit->lineEdit()->setInputMethodHints(
        Qt::ImhLatinOnly | Qt::ImhHiddenText | Qt::ImhNoPredictiveText | Qt::ImhNoAutoUppercase);
    DFontSizeManager::instance()->bind(m_repeatEdit, DFontSizeManager::T7);
    fieldsLayout->addWidget(m_repeatEdit);

    m_hintEdit = new DLineEdit(contentWidget);
    m_hintEdit->setFixedHeight(32);
    m_hintEdit->setObjectName("PasswordResetDialog_HintEdit");
    m_hintEdit->setPlaceholderText(tr("Password hint"));
    m_hintEdit->lineEdit()->setMaxLength(14);
    m_hintEdit->lineEdit()->setContextMenuPolicy(Qt::NoContextMenu);
    DFontSizeManager::instance()->bind(m_hintEdit, DFontSizeManager::T7);
    fieldsLayout->addWidget(m_hintEdit);

    mainLayout->addLayout(fieldsLayout);

    QHBoxLayout *strengthLayout = new QHBoxLayout;
    strengthLayout->setContentsMargins(0, 12, 16, 4);
    strengthLayout->setSpacing(4);
    strengthLayout->addStretch();
    for (int i = 0; i < 3; ++i) {
        QFrame *bar = new QFrame(contentWidget);
        bar->setFixedSize(10, 4);
        m_strengthBars[i] = bar;
        strengthLayout->addWidget(bar);
    }
    mainLayout->addLayout(strengthLayout);

    m_statusLabel = new QLabel(contentWidget);
    m_statusLabel->setAlignment(Qt::AlignCenter);
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setVisible(false);
    mainLayout->addWidget(m_statusLabel);
    mainLayout->addSpacing(8);

    addContent(contentWidget);

    const int cancelButtonIndex = addButton(tr("Cancel"));
    const int confirmButtonIndex = addButton(tr("Reset Password"), true, DDialog::ButtonRecommend);

    QObject::connect(this, &DDialog::buttonClicked, this,
                     [this, cancelButtonIndex, confirmButtonIndex](int index, const QString &) {
        if (index == cancelButtonIndex) {
            reject();
            return;
        }
        if (index == confirmButtonIndex) {
            if (!validateInputs()) {
                return;
            }
            if (!resetPasswordWithToken(m_ctx, m_passwordEdit->text())) {
                showError(tr("Failed to reset password, please try again."));
                return;
            }

            m_capturedHint = m_hintEdit->text().simplified();
            setPasswordHint(m_ctx, m_capturedHint);

            if (!m_ctx.isLock) {
                QDBusInterface login1User(QStringLiteral("org.freedesktop.login1"),
                                          QStringLiteral("/org/freedesktop/login1/user/%1").arg(m_ctx.uid),
                                          QStringLiteral("org.freedesktop.login1.User"),
                                          QDBusConnection::systemBus());
                if (login1User.isValid()) {
                    QDBusReply<void> termReply = login1User.call(QStringLiteral("Terminate"));
                    if (!termReply.isValid()) {
                        qWarning() << "[SQ-Helper] Terminate user session failed:" << termReply.error().message();
                    }
                }
            }

            accept();
            return;
        }
        reject();
    });

    QObject::connect(m_passwordEdit, &DLineEdit::textChanged, this, [this](const QString &text) {
        clearAlert(m_passwordEdit);
        m_passwordLevel = static_cast<int>(
            dccV25::PwqualityManager::instance()->GetNewPassWdLevel(text));
        updateStrengthIndicator(m_passwordLevel);
    });
    QObject::connect(m_repeatEdit, &DLineEdit::textChanged, this, [this]() {
        clearAlert(m_repeatEdit);
    });
    QObject::connect(m_hintEdit, &DLineEdit::textChanged, this, [this]() {
        clearAlert(m_hintEdit);
    });
    QObject::connect(DGuiApplicationHelper::instance(), &DGuiApplicationHelper::themeTypeChanged,
                     this, [this]() { updateStrengthIndicator(m_passwordLevel); });

    updateStrengthIndicator(0);

    InputMethodBackend backend = detectInputMethodBackend();
    const QList<QLineEdit *> edits {
        m_passwordEdit->lineEdit(),
        m_repeatEdit->lineEdit(),
        m_hintEdit->lineEdit()
    };

    QObject::connect(qApp, &QApplication::focusChanged, this,
                     [backend, edits](QWidget *, QWidget *now) {
        if (edits.contains(qobject_cast<QLineEdit *>(now))) {
            ensureInputMethodActivated(backend, now, QStringLiteral("pwd-focus-changed"));
        }
    });

    QTimer::singleShot(0, this, [this] {
        const QList<QLineEdit *> lineEdits {
            m_passwordEdit->lineEdit(),
            m_repeatEdit->lineEdit(),
            m_hintEdit->lineEdit()
        };
        if (!lineEdits.isEmpty()) {
            show();
            raise();
            activateWindow();
            if (QWindow *window = windowHandle()) {
                window->raise();
                window->requestActivate();
            }
            // X11 下主动 grab 鼠标和键盘，确保 dialog 完全捕获输入事件；
            // Wayland 下跨进程 grab 受 compositor 限制
            if (!QGuiApplication::platformName().contains(QStringLiteral("wayland"), Qt::CaseInsensitive)) {
                if (QWindow *w = windowHandle()) {
                    w->setMouseGrabEnabled(true);
                    w->setKeyboardGrabEnabled(true);
                }
            }
            lineEdits.first()->setFocus(Qt::OtherFocusReason);
            refreshInputMethod(lineEdits.first());
        }
    });

    if (!edits.isEmpty()) {
        setupImeForWidget(backend, edits.first());
    }
}

bool PasswordResetDialog::validateInputs()
{
    clearAlert(m_passwordEdit);
    clearAlert(m_repeatEdit);
    clearAlert(m_hintEdit);
    m_statusLabel->setVisible(false);

    auto *pwManager = dccV25::PwqualityManager::instance();
    auto error = pwManager->verifyPassword(m_ctx.fullName, m_passwordEdit->text());
    if (error != PW_ERR_SAME_AS_USERNAME) {
        error = pwManager->verifyPassword(m_ctx.userName, m_passwordEdit->text());
    }
    if (error != PW_NO_ERR) {
        m_passwordEdit->lineEdit()->setProperty("_d_dtk_lineedit_opacity", false);
        m_passwordEdit->setAlert(true);
        m_passwordEdit->showAlertMessage(pwManager->getErrorTips(error), m_passwordEdit, 3000);
        focusAndSelect(m_passwordEdit);
        return false;
    }

    if (m_repeatEdit->text().isEmpty()) {
        m_repeatEdit->lineEdit()->setProperty("_d_dtk_lineedit_opacity", false);
        m_repeatEdit->setAlert(true);
        m_repeatEdit->showAlertMessage(tr("Password cannot be empty"), m_repeatEdit, 3000);
        focusAndSelect(m_repeatEdit);
        return false;
    }

    if (m_repeatEdit->text() != m_passwordEdit->text()) {
        m_repeatEdit->lineEdit()->setProperty("_d_dtk_lineedit_opacity", false);
        m_repeatEdit->setAlert(true);
        m_repeatEdit->showAlertMessage(tr("Passwords do not match"), m_repeatEdit, 3000);
        focusAndSelect(m_repeatEdit);
        return false;
    }

    const QString password = m_passwordEdit->text();
    const QString hint = m_hintEdit->text();
    if (!hint.isEmpty()) {
        for (const QChar ch : password) {
            if (hint.contains(ch)) {
                m_hintEdit->lineEdit()->setProperty("_d_dtk_lineedit_opacity", false);
                m_hintEdit->setAlert(true);
                m_hintEdit->showAlertMessage(
                    tr("The hint is visible to all users. Do not include the password here."),
                    m_hintEdit, 3000);
                focusAndSelect(m_hintEdit);
                return false;
            }
        }
    }

    return true;
}

void PasswordResetDialog::updateStrengthIndicator(int level)
{
    static const QColor levelColors[3] {
        QColor(QStringLiteral("#FF5736")),
        QColor(QStringLiteral("#FFAA00")),
        QColor(QStringLiteral("#15BB18"))
    };

    const QColor inactiveColor = palette().color(QPalette::Button);
    for (int i = 0; i < 3; ++i) {
        QFrame *bar = m_strengthBars[i];
        if (!bar) {
            continue;
        }
        const QColor color = (level > 0 && i < level) ? levelColors[level - 1] : inactiveColor;
        bar->setStyleSheet(QStringLiteral("background-color: %1; border-radius: 2px;")
                               .arg(color.name(QColor::HexRgb)));
    }
}

void PasswordResetDialog::showError(const QString &message)
{
    if (!m_statusLabel) {
        return;
    }
    m_statusLabel->setText(message);
    m_statusLabel->setVisible(!message.isEmpty());
}

void PasswordResetDialog::clearAlert(DLineEdit *edit)
{
    if (!edit || !edit->isAlert()) {
        return;
    }
    edit->hideAlertMessage();
    edit->lineEdit()->setProperty("_d_dtk_lineedit_opacity", true);
    edit->setAlert(false);
}

void PasswordResetDialog::focusAndSelect(DLineEdit *edit)
{
    if (!edit) {
        return;
    }
    edit->lineEdit()->setFocus(Qt::OtherFocusReason);
    edit->lineEdit()->selectAll();
}

QString PasswordResetDialog::getPassword() const
{
    return m_passwordEdit ? m_passwordEdit->text() : QString();
}

QString PasswordResetDialog::getPasswordHint() const
{
    return m_hintEdit ? m_hintEdit->text().simplified() : m_capturedHint;
}
