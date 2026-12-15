//SPDX-FileCopyrightText: 2018 - 2026 UnionTech Software Technology Co., Ltd.
//
//SPDX-License-Identifier: GPL-3.0-or-later
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "accountsworker.h"
#include "user.h"
#include "usermodel.h"
#include "syncdbusproxy.h"
#include "accountsdbusproxy.h"
#include "userdbusproxy.h"
#include "securitydbusproxy.h"

#include <ddbussender.h>
#include <DDesktopServices>

#include <QtConcurrent>
#include <QFutureWatcher>
#include <QPointer>
#include <QStandardPaths>
#include <QRegularExpression>
#include <QRegularExpressionMatch>
#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusReply>
#include <QDBusInterface>
#include <QSharedPointer>
#include <DSysInfo>
#include <QDateTime>
#include <QUrl>
#include <QLocale>
#include <QXmlStreamReader>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include <pwd.h>
#include <tuple>
#include <unistd.h>
#include <libintl.h>
#include <crypt.h>
#include <errno.h>
#include <fcntl.h>
#include <mutex>
#include <signal.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <PolkitQt1/Authority>
#include <qlogging.h>
#include <QDBusUnixFileDescriptor>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
using namespace PolkitQt1;

using namespace dccV25;
DCORE_USE_NAMESPACE
DGUI_USE_NAMESPACE

namespace {
// 外部 AD 翻译资源约定的安装路径
const QString kDomainPasswordTranslationPath =
    QStringLiteral("/usr/share/dde-control-center/addomain/dde-control-center_PABC_%1.ts");

const QString kLoginService = QStringLiteral("org.freedesktop.login1");
const QString kLoginManagerPath = QStringLiteral("/org/freedesktop/login1");
const QString kLoginManagerInterface = QStringLiteral("org.freedesktop.login1.Manager");
const QString kLoginSessionInterface = QStringLiteral("org.freedesktop.login1.Session");

// 密码加密算法前缀映射，按优先级排序（从高到低）
// 注意：顺序除非产品要求不要变更
const QList<QPair<QString, QString>> kPasswordAlgorithmPrefixes = {
    {"sm3",      "$sm3$"},
    {"yescrypt", "$y$"},
    {"sha512",   "$6$"},
    {"sha256",   "$5$"}
};

// 根据算法名称获取前缀的辅助函数
QString getAlgorithmPrefix(const QString &algorithm) {
    for (const auto &pair : kPasswordAlgorithmPrefixes) {
        if (pair.first.toLower() == algorithm.toLower()) {
            return pair.second;
        }
    }
    return QString();
}

const QString SecurityQuestionsAction = QStringLiteral("securityQuestionsAction");

// Serialize the questions into the JSON payload the daemon expects over the fd.
QByteArray serializeSecurityQuestions(const QList<SecretQuestionItem> &securityQuestions)
{
    QJsonArray arr;
    for (const auto &item : securityQuestions) {
        QJsonObject obj;
        obj[QStringLiteral("id")] = item.id;
        obj[QStringLiteral("encryptedAnswer")] = QString::fromLatin1(item.encryptedAnswer.toBase64());
        arr.append(obj);
    }
    QJsonObject payload;
    payload[QStringLiteral("questions")] = arr;
    payload[QStringLiteral("committed")] = true;
    return QJsonDocument(payload).toJson(QJsonDocument::Compact);
}
} // anonymous namespace

AccountsWorker::AccountsWorker(UserModel *userList, QObject *parent)
    : QObject(parent)
    , m_accountsInter(new AccountsDBusProxy(this))
    , m_userQInter(new UserDBusProxy(QString("/org/deepin/dde/Accounts1/User%1").arg(getuid()), this))
    , m_syncInter(new SyncDBusProxy(this))
    , m_securityInter(new SecurityDBusProxy(this))
    , m_userModel(userList)
    , m_daemonAccountCfg(DConfig::create("org.deepin.dde.daemon", "org.deepin.dde.daemon.account", QString(), this))
    , m_accountCfg(DConfig::create("org.deepin.dde.control-center", "org.deepin.dde.control-center.accounts", QString(), this))
    , m_sessionUiCfg(DConfig::create("org.deepin.dde.session.ui", "org.deepin.dde.session.ui", QString(), this))
{
    struct passwd *pws;
    pws = getpwuid(getuid());
    m_currentUserName = QString(pws->pw_name);
    m_userModel->setCurrentUserName(m_currentUserName);
    m_userModel->setIsSecurityHighLever(hasOpenSecurity());

    connect(m_accountCfg, &DConfig::valueChanged, this,
            [this](const QString &key) {
                if (key == QLatin1String("hideUserlistForNonadmin"))
                    updateHideUserlistForNonadmin();
                else if (key == QLatin1String("domainUserModifyPasswordEnable"))
                    updateDomainUserModifyPasswordEnable();
                else if (key == QLatin1String("securityQuestions"))
                    Q_EMIT securityQuestionsStatusChanged();
            });

    // 账户配置须在用户数据加载前初始化。
    updateHideUserlistForNonadmin();
    updateDomainUserModifyPasswordEnable();

    connect(m_sessionUiCfg, &DConfig::valueChanged, this, [this](const QString &key) {
        if (key == QLatin1String("showUserNotice"))
            updateLoginSettingsEnabled();
    });
    updateLoginSettingsEnabled();

    connect(m_accountsInter, &AccountsDBusProxy::UserListChanged, this, &AccountsWorker::onUserListChanged, Qt::QueuedConnection);
    connect(m_accountsInter, &AccountsDBusProxy::GroupListChanged, this, &AccountsWorker::onGroupListChanged, Qt::QueuedConnection);
    connect(m_accountsInter, &AccountsDBusProxy::UserAdded, this, &AccountsWorker::addUser, Qt::QueuedConnection);
    connect(m_accountsInter, &AccountsDBusProxy::UserDeleted, this, &AccountsWorker::removeUser, Qt::QueuedConnection);
    connect(m_accountsInter, &AccountsDBusProxy::SessionsChanged, this, &AccountsWorker::updateUserOnlineStatus);

    QDBusPendingReply<QString> reply  = m_accountsInter->FindUserById(pws->pw_uid);
     QString currentUserPath = reply.value();
    if (!currentUserPath.isEmpty()) {
        onUserListChanged({currentUserPath});
    }
    onUserListChanged(m_accountsInter->userList());
    updateUserOnlineStatus(m_accountsInter->sessions());

    auto bus = QDBusConnection::systemBus();
    bus.connect(kLoginService, kLoginManagerPath, kLoginManagerInterface, QStringLiteral("SessionNew"),
                this, SLOT(updateRemoteUsers()));
    bus.connect(kLoginService, kLoginManagerPath, kLoginManagerInterface, QStringLiteral("SessionRemoved"),
                this, SLOT(updateRemoteUsers()));
    // The desktop logs out before logind necessarily removes its session record.
    bus.connect(QStringLiteral("org.freedesktop.DisplayManager"), QStringLiteral("/org/freedesktop/DisplayManager"),
                QStringLiteral("org.freedesktop.DisplayManager"), QStringLiteral("SessionRemoved"),
                this, SLOT(updateRemoteUsers()));
    QMetaObject::invokeMethod(this, &AccountsWorker::updateRemoteUsers, Qt::QueuedConnection);

    getAllGroups();
    getPresetGroups();

    if(DSysInfo::UosServer != DSysInfo::uosType()) {
        m_userModel->setAutoLoginVisable(true);
        m_userModel->setNoPassWordLoginVisable(true);
    } else {
        m_userModel->setAutoLoginVisable(true);
        m_userModel->setNoPassWordLoginVisable(false);
    }

    m_userModel->setQuickLoginVisible(m_accountsInter->quickLoginEnabled());
    connect(m_accountsInter, &AccountsDBusProxy::QuickLoginEnabledChanged, m_userModel, &UserModel::setQuickLoginVisible);

    checkHasSecretKeyInterface();
}

bool AccountsWorker::getAccountBoolConfig(const QString &key) const
{
    return m_accountCfg && m_accountCfg->isValid()
        && m_accountCfg->value(key, false).toBool();
}

QString AccountsWorker::securityQuestionsStatus() const
{
    if (m_accountCfg && m_accountCfg->isValid())
        return m_accountCfg->value(QStringLiteral("securityQuestions"), QStringLiteral("Enabled")).toString();
    return QStringLiteral("Enabled");
}

void AccountsWorker::updateHideUserlistForNonadmin()
{
    m_userModel->setHideUserlistForNonadmin(getAccountBoolConfig(QStringLiteral("hideUserlistForNonadmin")));
}

void AccountsWorker::updateDomainUserModifyPasswordEnable()
{
    m_userModel->setDomainUserModifyPasswordEnable(getAccountBoolConfig(QStringLiteral("domainUserModifyPasswordEnable")));
}

void AccountsWorker::updateLoginSettingsEnabled()
{
    // 用户须知开启后必须经过 greeter，自动登录/免密登录会跳过它
    const bool noticeOn = m_sessionUiCfg && m_sessionUiCfg->isValid()
            && m_sessionUiCfg->value(QStringLiteral("showUserNotice"), false).toBool();
    m_userModel->setLoginSettingsEnabled(!noticeOn);
}

void AccountsWorker::getAllGroups()
{
    QDBusPendingReply<QStringList> reply = m_accountsInter->GetGroups();
    QDBusPendingCallWatcher *groupResult = new QDBusPendingCallWatcher(reply, this);
    connect(groupResult, &QDBusPendingCallWatcher::finished, this, &AccountsWorker::getAllGroupsResult);
}

void AccountsWorker::getGroupInfoByName(const QString &groupName, QString &resInfoJson)
{
    QString info;

    QDBusPendingReply<QString> reply = m_accountsInter->GetGroupInfoByName(groupName);
    QDBusPendingCallWatcher *groupResult = new QDBusPendingCallWatcher(reply, this);
    connect(groupResult, &QDBusPendingCallWatcher::finished, this, [&resInfoJson](QDBusPendingCallWatcher *watch) {
        QDBusPendingReply<QString> reply = *watch;
        if (!watch->isError()) {
            resInfoJson = reply.value();
        } else {
            qDebug() << "getGroupInfoByName error." << watch->error();
        }
        watch->deleteLater();
    });

    groupResult->waitForFinished();
}

void AccountsWorker::getAllGroupsResult(QDBusPendingCallWatcher *watch)
{
    QDBusPendingReply<QStringList> reply = *watch;
    if (!watch->isError()) {
        m_userModel->setAllGroups(reply.value());

        QStringList disabledGroups;
        QJsonDocument jsonDocument;
        QJsonObject jsonObject;
        QString info;

        foreach (auto name, reply.value()) {
            getGroupInfoByName(name, info);
            jsonDocument = QJsonDocument::fromJson(info.toLocal8Bit());
            jsonObject = jsonDocument.object();

            bool res = false;
            int gid = jsonObject.value("Gid").toString().toInt(&res);
            if (res && 1000 > gid) {
                if (!disabledGroups.contains(name))
                    disabledGroups.append(name);
            }
        }
        m_userModel->setDisabledGroups(disabledGroups);
    } else {
        qDebug() << "getAllGroupsResult error." << watch->error();
    }
    watch->deleteLater();
}

void AccountsWorker::getPresetGroups()
{
    int userType = DSysInfo::UosServer == DSysInfo::uosType() ? 0 : 1;
    QDBusPendingReply<QStringList> reply = m_accountsInter->GetPresetGroups(userType);
    QDBusPendingCallWatcher *presetGroupsResult = new QDBusPendingCallWatcher(reply, this);
    connect(presetGroupsResult, &QDBusPendingCallWatcher::finished, this, &AccountsWorker::getPresetGroupsResult);
}

void AccountsWorker::getPresetGroupsResult(QDBusPendingCallWatcher *watch)
{
    QDBusPendingReply<QStringList> reply = *watch;
    if (!watch->isError()) {
        m_userModel->setPresetGroups(reply.value());
    } else {
        qDebug() << "getPresetGroupsResult error." << watch->error();
    }
    watch->deleteLater();
}

void AccountsWorker::getUOSID(QString &uosid)
{
    const auto &result = m_syncInter->UOSID();
    if (!result.isEmpty()) {
        uosid = result;
    }
}

void AccountsWorker::getUUID(QString &uuid)
{
    QVariant retUUID = m_userQInter->uuid();
    uuid = retUUID.toString();
}

void AccountsWorker::localBindCheck(User *user, const QString &uosid, const QString &uuid)
{
    Q_UNUSED(user)
    QFutureWatcher<BindCheckResult> *watcher = new QFutureWatcher<BindCheckResult>(this);
    connect(watcher, &QFutureWatcher<BindCheckResult>::finished, [this, watcher] {
        BindCheckResult result = watcher->result();
        if (result.error.isEmpty())
            Q_EMIT localBindUbid(result.ubid);
        else
            Q_EMIT localBindError(result.error);
        watcher->deleteLater();
    });
    QFuture<BindCheckResult> future = QtConcurrent::run(&AccountsWorker::checkLocalBind, this, uosid, uuid);
    watcher->setFuture(future);
}

void AccountsWorker::startResetPasswordExec(User *user)
{
    qInfo() << "Begin Resetpassword";
    UserDBusProxy *userInter = m_userInters.value(user);
    auto reply = userInter->SetPassword("");
    reply.waitForFinished();
    Q_EMIT user->startResetPasswordReplied(reply.error().message());
}

void AccountsWorker::asyncSecurityQuestionsCheck(User *user)
{
    QPointer<User> userGuard(user);
    UserDBusProxy *userInter = m_userInters.value(user);
    if (!userInter) {
        qWarning() << "Security questions check failed, user interface is null, user:"
                   << (user ? user->name() : "null");
        return;
    }

    QDBusPendingCall call = userInter->GetSecretQuestions();
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [userGuard, watcher] {
        QDBusPendingReply<QList<int>> reply = *watcher;
        QList<int> result;
        if (reply.isError()) {
            qWarning() << "Security questions check failed, GetSecretQuestions error:"
                       << reply.error().message();
            result = {-1};
        } else {
            result = reply.value();
        }

        if (userGuard && result.size() != SECURITY_QUESTIONS_ERROR_COUNT) {
            Q_EMIT userGuard->startSecurityQuestionsCheckReplied(result);
        }

        watcher->deleteLater();
    });
}

void AccountsWorker::setPasswordHint(User *user, const QString &passwordHint)
{
    UserDBusProxy *userInter = m_userInters.value(user);
    Q_ASSERT(userInter);

    userInter->SetPasswordHint(passwordHint);
}

bool AccountsWorker::requestSecurityQuestionsAuth()
{
    qInfo() << "Request security questions auth via daemon";

    if (!m_userQInter) {
        qWarning() << "Request security questions auth failed: invalid user interface";
        return false;
    }

    // Only one authentication session may own the pipe at a time; overlapping
    // requests would otherwise overwrite m_sqWriteFd and lose a descriptor.
    if (m_sqAuthPending || m_sqWriteFd >= 0) {
        qWarning() << "Request security questions auth failed: another session is active";
        return false;
    }

    int fds[2];
    if (::pipe2(fds, O_CLOEXEC) != 0) {
        qWarning() << "Request security questions auth failed, pipe create error, errno:" << errno;
        return false;
    }

    // The daemon authenticates before it starts reading, so opening the dialog
    // only happens after polkit accepted the caller.
    QDBusUnixFileDescriptor dbusReadFd(fds[0]);
    ::close(fds[0]); // QDBusUnixFileDescriptor duplicated it already

    const quint64 requestId = ++m_sqAuthRequestId;
    m_sqAuthPending = true;
    QDBusPendingReply<> reply = m_userQInter->SetSecretQuestions(dbusReadFd);
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(reply, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, watcher, writeFd = fds[1], requestId]() {
        watcher->deleteLater();
        if (requestId != m_sqAuthRequestId) {
            // A newer request or cancel superseded this one.
            ::close(writeFd);
            return;
        }
        m_sqAuthPending = false;
        if (watcher->isError()) {
            qWarning() << "Request security questions auth failed:" << watcher->error().message();
            ::close(writeFd);
            Q_EMIT checkAuthError(watcher->error().message(), SecurityQuestionsAction);
            return;
        }
        m_sqWriteFd = writeFd;
        Q_EMIT checkAuthSuccess(SecurityQuestionsAction);
    });
    return true;
}

void AccountsWorker::setSecurityQuestions(User *user,
                                         const QList<SecretQuestionItem> &securityQuestions)
{
    if (m_sqWriteFd < 0) {
        qWarning() << "Set security questions expired, no write fd, user:"
                   << (user ? user->name() : "null");
        Q_EMIT user->setSecurityQuestionsReplied(QStringLiteral("expired"));
        return;
    }

    const QByteArray data = serializeSecurityQuestions(securityQuestions);

    // Write the whole payload and close the pipe so the daemon's read returns.
    const char *writePtr = data.constData();
    size_t writeRemaining = static_cast<size_t>(data.size());
    bool writeSucceeded = true;

    // Ignore SIGPIPE once so a closed daemon read end is reported as EPIPE
    // instead of terminating the control center.
    static std::once_flag sigpipeOnce;
    std::call_once(sigpipeOnce, [] { ::signal(SIGPIPE, SIG_IGN); });

    while (writeRemaining > 0) {
        ssize_t written = ::write(m_sqWriteFd, writePtr, writeRemaining);
        if (written < 0 && errno == EINTR)
            continue;
        if (written <= 0) {
            qWarning() << "write security questions data failed, errno:" << errno;
            writeSucceeded = false;
            break;
        }
        writePtr += written;
        writeRemaining -= static_cast<size_t>(written);
    }
    ::close(m_sqWriteFd);
    m_sqWriteFd = -1;

    Q_EMIT user->setSecurityQuestionsReplied(writeSucceeded ? QString()
                                                            : QStringLiteral("pipe write failed"));
}

void AccountsWorker::cancelSecurityQuestions()
{
    ++m_sqAuthRequestId;
    m_sqAuthPending = false;
    if (m_sqWriteFd >= 0) {
        qInfo() << "Cancel security questions, closing fd without data";
        ::close(m_sqWriteFd);
        m_sqWriteFd = -1; // The daemon reads EOF, i.e. no data, and discards.
    }
}

void AccountsWorker::checkHasSecretKeyInterface()
{
    if (!m_userQInter) {
        qWarning() << "m_userQInter is null, can not check security question password reset interface";
        return;
    }

    // Probe the daemon through D-Bus introspection instead of calling the
    // method, so no side effect is triggered on old daemons.
    const QDBusInterface *iface = m_userQInter->interface();
    if (!iface) {
        qWarning() << "Check security question password reset interface failed, user interface is null";
        m_hasSecretKeyInterface = true;
        Q_EMIT hasSecretKeyInterfaceAvailable(true);
        return;
    }

    QDBusInterface introspectable(iface->service(), iface->path(),
                                  QLatin1String("org.freedesktop.DBus.Introspectable"),
                                  iface->connection());
    QDBusPendingCall call = introspectable.asyncCall(QLatin1String("Introspect"));
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, watcher]() {
        watcher->deleteLater();
        QDBusPendingReply<QString> reply = *watcher;

        if (reply.isError()) {
            qWarning() << "Check security question password reset interface failed:"
                       << reply.error().message();
            m_hasSecretKeyInterface = true;
            Q_EMIT hasSecretKeyInterfaceAvailable(true);
            return;
        }

        const QString xml = reply.value();
        if (xml.isEmpty()) {
            qWarning() << "Check security question password reset interface failed, introspect returned empty";
            m_hasSecretKeyInterface = true;
            Q_EMIT hasSecretKeyInterfaceAvailable(true);
            return;
        }

        const bool found = xml.contains(QLatin1String("<method name=\"HasSecretKey\""));
        m_hasSecretKeyInterface = found;
        Q_EMIT hasSecretKeyInterfaceAvailable(found);
        qInfo() << "daemon security question password reset interface check:"
                << (found ? "supported" : "NOT supported");
    });
}

bool AccountsWorker::hasSecretKeyInterface() const
{
    return m_hasSecretKeyInterface;
}

void AccountsWorker::deleteGroup(const QString &group)
{
    QDBusPendingCall call = m_accountsInter->deleteGroup(group);
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, group] (QDBusPendingCallWatcher* call) {
        if (call->isError()) {
            qWarning() << "Delete group " << group << " failed, error:" << call->error().message();
            Q_EMIT updateGroupFailed(group);
            return;
        }
        Q_EMIT updateGroupFinished(AccountsWorker::OperateType::Delete, call->isValid(), group);
    });
}

void AccountsWorker::createGroup(const QString &group, uint32_t gid, bool isSystem)
{
    QDBusPendingCall call = m_accountsInter->createGroup(group, gid, isSystem);
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, group, gid] (QDBusPendingCallWatcher* call) {
        if (call->isError()) {
            qWarning() << "Create group, gid: " << gid << ", created group `" << group << "` failed, error:" << call->error().message();
            Q_EMIT createGroupFailed(group);
            return;
        }

        Q_EMIT updateGroupFinished(AccountsWorker::OperateType::Create, call->isValid());
    });
}

void AccountsWorker::modifyGroup(const QString &oldGroup, const QString &newGroup, uint32_t gid)
{
    QDBusPendingCall call = m_accountsInter->modifyGroup(oldGroup, newGroup, gid);
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, oldGroup, newGroup] (QDBusPendingCallWatcher* call) {
        if (call->isError()) {
            qWarning() << "Modify group from " << oldGroup << " to " << newGroup << " failed, error:" << call->error().message();
            // 这里返回旧的 groupname， 因为 model 中的数据还没更新，给一个新的是定位不到 model 的 index 来触发 datachanged
            Q_EMIT updateGroupFailed(oldGroup);
            return;
        }

        Q_EMIT updateGroupFinished(AccountsWorker::OperateType::Modify, call->isValid());
    });
}

bool AccountsWorker::hasOpenSecurity()
{
    if (!m_securityInter->isServiceAvailable()) {
        return false;
    }
    const auto &value = m_securityInter->Status();
    if (value.isEmpty()) {
        qWarning() << m_securityInter->lastError();
        return false;
    }
    if (value == "open")
        return true;
    return false;
}

SecurityLever AccountsWorker::getSecUserLeverbyname(QString userName)
{
    if (!m_securityInter->isServiceAvailable()) {
        return SecurityLever::Standard;
    }
    std::tuple<QString, QString> result = m_securityInter->GetSEUserByName(userName);
    const auto &value = std::get<0>(result);
    if (value.isEmpty()) {
        qWarning() << m_securityInter->lastError();
        return SecurityLever::Standard;
    }

    if (value == QStringLiteral("sysadm_u")) {
        return SecurityLever::Sysadm;
    }
    if (value == QStringLiteral("secadm_u")) {
        return SecurityLever::Secadm;
    }
    if (value == QStringLiteral("audadm_u")) {
        return SecurityLever::Audadm;
    }
    if (value == QStringLiteral("auditadm_u")) {
        return SecurityLever::Auditadm;
    }

    return SecurityLever::Standard;
}

void AccountsWorker::checkPwdLimitLevel(int level)
{
    // 密码校验失败并且安全中心密码安全等级不为低，弹出跳转到安全中心的对话框，低、中、高等级分别对应的值为1、2、3
    QDBusInterface interface(QStringLiteral("com.deepin.defender.daemonservice"),
                             QStringLiteral("/com/deepin/defender/daemonservice"),
                             QStringLiteral("com.deepin.defender.daemonservice"));
    if (!interface.isValid()) {
        return;
    }
    QDBusReply<int> pwdLimitLevel = interface.call("GetPwdLimitLevel");
    if (pwdLimitLevel.error().type() == QDBusError::NoError && pwdLimitLevel >= level) {
        QDBusReply<QString> errorTips = interface.call("GetPwdError");
        if (!errorTips.value().isEmpty()) {
            Q_EMIT showSafetyPage(errorTips);
        }
    }
}

void AccountsWorker::showDefender()
{
    qDebug() << "showDefender call.....";
    QDBusPendingCall call = DDBusSender()
            .service("com.deepin.defender.hmiscreen")
            .interface("com.deepin.defender.hmiscreen")
            .path("/com/deepin/defender/hmiscreen")
            .method(QString("ShowPage"))
            .arg(QString("securitytools"))
            .arg(QString("login-safety"))
            .call();
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(call, this);
    watcher->waitForFinished();
    watcher->deleteLater();
}

void AccountsWorker::setGroups(User *user, const QStringList &usrGroups)
{
    UserDBusProxy *userInter = m_userInters[user];
    Q_ASSERT(userInter);

    userInter->SetGroups(usrGroups);
}

void AccountsWorker::active()
{
    for (auto it(m_userInters.cbegin()); it != m_userInters.cend(); ++it) {
        it.key()->setName(it.value()->property("UserName").toString());
        it.key()->setAutoLogin(it.value()->automaticLogin());
        it.key()->setNopasswdLogin(it.value()->noPasswdLogin());
        it.key()->setUserType(it.value()->accountType());
        it.key()->setAvatars(it.value()->iconList());
        it.key()->setGroups(it.value()->groups());
        it.key()->setCurrentAvatar(it.value()->iconFile());
        it.key()->setCreatedTime(it.value()->createdTime());
        it.key()->setGid(it.value()->gid());
        it.key()->setFullname(it.value()->fullName());
        it.key()->setIsCurrentUser(it.value()->property("UserName").toString() == m_currentUserName);
        it.key()->setId(it.value()->path());
    }
}

QString AccountsWorker::getCurrentUserName()
{
    return m_currentUserName;
}

QDBusPendingReply<bool, QString, int> AccountsWorker::isUsernameValid(const QString &name)
{
    QDBusPendingReply<bool, QString, int> reply = m_accountsInter->IsUsernameValid(name);
    reply.waitForFinished();
    return reply;
}

void AccountsWorker::randomUserIcon(User *user)
{
    QDBusPendingCall call = m_accountsInter->RandUserIcon();
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, [=] {
        if (!call.isError()) {
            QDBusPendingReply<QString> reply = call.reply();
            user->setCurrentAvatar(reply.value());
        }
        watcher->deleteLater();
    });
}

void AccountsWorker::createAccount(const User *user)
{
    qDebug() << "create account";

    QFutureWatcher<CreationResult *> *watcher = new QFutureWatcher<CreationResult *>(this);
    connect(watcher, &QFutureWatcher<CreationResult *>::finished, [this, watcher, user] {
        CreationResult *result = watcher->result();
        Q_EMIT accountCreationFinished(result);
        Q_EMIT requestMainWindowEnabled(true);
        watcher->deleteLater();
    });

    QFuture<CreationResult *> future = QtConcurrent::run(&AccountsWorker::createAccountInternal, this, user);
    Q_EMIT requestMainWindowEnabled(false);
    watcher->setFuture(future);
}

void AccountsWorker::updateGroupinfo()
{
    m_userModel->setAllGroups(m_accountsInter->GetGroups());
}

void AccountsWorker::setAvatar(User *user, const QString &iconPath)
{
    qDebug() << "set account avatar";
    UserDBusProxy *ui = m_userInters[user];
    Q_ASSERT(ui);

    ui->SetIconFile(iconPath);

    const QString appCacheDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (!appCacheDir.isEmpty()) {
        const QString avatarsDir = appCacheDir + QDir::separator() + "avatars";
        QDir().mkpath(avatarsDir);

        const QString markerFile = avatarsDir + QDir::separator() + "current";
        const QString absIcon = QFileInfo(iconPath).absoluteFilePath();
        if (absIcon.startsWith(avatarsDir + QDir::separator())) {
            const QString fileName = QFileInfo(absIcon).fileName();
            QSaveFile save(markerFile);
            if (save.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
                save.write(fileName.toUtf8());
                save.commit();
            }
        } else {
            QFile f(markerFile);
            if (f.exists()) {
                if (f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
                    f.close();
                }
            }
        }
    }
}

void AccountsWorker::setFullname(User *user, const QString &fullname)
{
   qInfo() << "fullname" << fullname;

    UserDBusProxy *ui = m_userInters[user];
    Q_ASSERT(ui);

    QDBusPendingCall call = ui->SetFullName(fullname);
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [=] {
        if (call.isError()) {
            Q_EMIT user->fullnameChanged(user->fullname());
        } else {
            Q_EMIT accountFullNameChangeFinished();
        }
        watcher->deleteLater();
    });
}

void AccountsWorker::deleteAccount(User *user, const bool deleteHome)
{
    QDBusPendingCall call = m_accountsInter->DeleteUser(user->name(), deleteHome);
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, user] (QDBusPendingCallWatcher* call) {
        Q_EMIT requestMainWindowEnabled(true);
        if (call->isError()) {
            qDebug() << Q_FUNC_INFO << call->error().message();
            Q_EMIT m_userModel->isCancelChanged();
        } else {
            if (!m_userInters.contains(user)) {
                call->deleteLater();
                return;
            }
            Q_EMIT m_userModel->deleteUserSuccess();
            removeUser(m_userInters.value(user)->path());
            getAllGroups();
        }
        call->deleteLater();
    });
    Q_EMIT requestMainWindowEnabled(false);
}

void AccountsWorker::setAutoLogin(User *user, const bool autoLogin)
{
    UserDBusProxy *ui = m_userInters[user];
    Q_ASSERT(ui);

    QDBusPendingCall call = ui->SetAutomaticLogin(autoLogin);
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [=] {
        if (call.isError()) {
            Q_EMIT user->autoLoginChanged(user->autoLogin());
        }
        watcher->deleteLater();
    });
}

void AccountsWorker::setQuickLogin(User *user, const bool quickLogin)
{
    UserDBusProxy *ui = m_userInters[user];
    Q_ASSERT(ui);

    QDBusPendingCall call = ui->SetQuickLogin(quickLogin);
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [=] {
        if (call.isError()) {
            Q_EMIT user->quickLoginChanged(user->quickLogin());
        }
        watcher->deleteLater();
    });
}

//切换账户权限
void AccountsWorker::setAdministrator(User *user, const bool asAdministrator)
{
    UserDBusProxy *ui = m_userInters[user];
    Q_ASSERT(ui);

    // because this operate need root permission, we must wait for finished and refersh result
    Q_EMIT requestMainWindowEnabled(false);

    QStringList lstGroups = ui->groups();
    if(!asAdministrator)
        lstGroups.removeOne("sudo");
    else
        lstGroups.append("sudo");

    QDBusPendingCall call = ui->SetGroups(lstGroups);
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [=] {
        if (call.isError()) {
            Q_EMIT user->userTypeChanged(user->userType());
        }
        Q_EMIT requestMainWindowEnabled(true);
        watcher->deleteLater();
    });
}

void AccountsWorker::loadUserList()
{
    onUserListChanged(m_accountsInter->userList());
}

void AccountsWorker::onUserListChanged(const QStringList &userList)
{
    for (const QString &path : userList) {
        if (!m_userModel->contains(path)) {
            addUser(path);
        }
    }
}

void AccountsWorker::onGroupListChanged(const QStringList &groupList)
{
    if (m_userModel)
        m_userModel->setAllGroups(groupList);
}

void AccountsWorker::setPassword(User *user, const QString &oldpwd, const QString &passwd, const QString &repeatPasswd, const bool needResult)
{
    if (!user)
        return;

    bool isDomainUser = m_userModel && m_userModel->isDomainUser(user->name());
    int exitCode = -1;
    if (needResult && isDomainUser && m_userModel->isDomainUserModifyPasswordEnable() && !getNetworkState()) {
        Q_EMIT user->passwordModifyFinished(exitCode, isDomainUser, "Password is not correct, No network connection");
        return;
    }

    QProcess process;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("LC_ALL", "C");
    process.setProcessEnvironment(env);
    process.setProcessChannelMode(QProcess::MergedChannels);

    process.start("/bin/bash", QStringList() << "-c" << QString("passwd"));
    if (user->passwordStatus() == NO_PASSWORD) {
        process.write(QString("%1\n%2\n").arg(passwd).arg(repeatPasswd).toLatin1());
    } else {
        process.write(QString("%1\n%2\n%3").arg(oldpwd).arg(passwd).arg(repeatPasswd).toLatin1());
    }

    process.closeWriteChannel();
    process.waitForFinished();

    if (needResult) {
        // process.exitCode() = 0 表示密码修改成功
        exitCode = process.exitCode();
        const QString& outputTxt = process.readAll();
        Q_EMIT user->passwordModifyFinished(exitCode, isDomainUser, outputTxt);
    }
}

bool AccountsWorker::getNetworkState()
{
    QDBusInterface interface("org.freedesktop.NetworkManager",
                             "/org/freedesktop/NetworkManager",
                             "org.freedesktop.DBus.Properties",
                             QDBusConnection::systemBus());
    if (!interface.isValid()) {
        return false;
    }

    QDBusReply<QDBusVariant> reply = interface.call("Get", "org.freedesktop.NetworkManager", "State");
    if (reply.isValid()) {
        int ret = reply.value().variant().toInt();
        // 接受本地（50）、站点（60）和全局（70）连接状态。
        return ret > 40 && ret <= 100;
    }

    return false;
}

QVariantMap AccountsWorker::parseDomainPasswordError(const QString &msg)
{
    QVariantMap result;
    if (msg.isEmpty())
        return result;

    if (m_adDomainErrorDetailMap.isEmpty())
        m_adDomainErrorDetailMap = getLocalXmlTranslations();

    const QString serverTitle = "Server message:";
    const QString serverTitle2 = "BAD PASSWORD:";

    QString title;
    QString content;

    if (msg.contains("Password is not correct, No network connection")) {
        title = getTranslation("Password change failed");
        content = getTranslation("Password is not correct, No network connection");
    } else {
        const QStringList lines = msg.split("\n", Qt::SkipEmptyParts);
        for (const QString &line : lines) {
            if (!line.contains(serverTitle) && !line.contains(serverTitle2))
                continue;

            QString validServer = line.contains(serverTitle2) ? serverTitle2 : serverTitle;
            int index = line.indexOf(validServer);
            QString target = line;
            if (index != -1)
                target.remove(0, index);

            const QStringList parts = target.split(validServer, Qt::SkipEmptyParts);
            if (parts.size() == 1) {
                title = getTranslation("Password change failed");
                content = parts.at(0).trimmed();
            } else if (parts.size() >= 2) {
                title = parts.at(0).trimmed();
                content = parts.at(1).trimmed();
            }
            title = getTranslation(title.replace('.', ""));
            content = getTranslation(content);
            break;
        }
    }

    if (title.isEmpty() || content.isEmpty())
        return result;

    // 未识别的远端错误统一显示为"复杂度约束"提示
    if (!content.isEmpty()
        && !m_adDomainErrorDetailMap.keys().contains(content)
        && !m_adDomainErrorDetailMap.values().contains(content)) {
        content = getTranslation("complexity constraints");
    }

    // 翻译文本中的字面 \n 转换为富文本段落，供界面完整换行展示
    bool richText = false;
    if (content.contains("\\n")) {
        const QStringList lines = content.split("\\n", Qt::SkipEmptyParts);
        QString richContent;
        for (const QString &line : lines)
            richContent += "<p style=\"margin-left: 10px; text-align: left;\">" + line.toHtmlEscaped() + "</p>";
        content = richContent;
        richText = true;
    }

    result["title"] = title;
    result["content"] = content;
    result["richText"] = richText;
    return result;
}

QMap<QString, QString> AccountsWorker::getLocalXmlTranslations()
{
    QMap<QString, QString> translationsMap;

    QFile file(kDomainPasswordTranslationPath.arg(QLocale::system().name()));
    if (!file.exists() || !file.open(QIODevice::ReadOnly | QIODevice::Text))
        return translationsMap;

    QXmlStreamReader xml(&file);
    while (!xml.atEnd() && !xml.hasError()) {
        xml.readNext();
        if (xml.isStartElement() && xml.name() == "message") {
            QString source;
            QString translation;
            while (xml.readNextStartElement()) {
                if (xml.name() == "source")
                    source = xml.readElementText();
                else if (xml.name() == "translation")
                    translation = xml.readElementText();
            }
            if (!source.isEmpty() && !translation.isEmpty())
                translationsMap[source] = translation;
        }
    }
    file.close();

    return translationsMap;
}

QString AccountsWorker::getTranslation(const QString &content)
{
    const QString data = content.toLower();
    const auto keys = m_adDomainErrorDetailMap.keys();
    if (keys.contains(data))
        return m_adDomainErrorDetailMap.value(data);

    for (const auto &key : keys) {
        if (data.contains(key.toLower()))
            return m_adDomainErrorDetailMap.value(key);
    }

    return content;
}

void AccountsWorker::resetPassword(User *user, const QString &password)
{
    auto reply = m_userInters.value(user)->SetPassword(cryptUserPassword(password));
    reply.waitForFinished();

    Q_EMIT user->passwordResetFinished(reply.error().message());
}

bool AccountsWorker::deleteUserIcon(User *user, const QString &iconPath)
{
    Q_UNUSED(user)
    const QString absPath = QFileInfo(QUrl::fromUserInput(iconPath).toLocalFile()).absoluteFilePath();
    const QString appCacheDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (appCacheDir.isEmpty())
        return false;

    const QString avatarsPath = appCacheDir + QDir::separator() + "avatars" + QDir::separator();
    if (!absPath.startsWith(avatarsPath) || !QFile::remove(absPath))
        return false;

    const QString avatarsDir = appCacheDir + QDir::separator() + "avatars";
    const QString markerFile = avatarsDir + QDir::separator() + "current";
    QFile mf(markerFile);
    if (mf.exists() && mf.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QByteArray content = mf.readAll();
        mf.close();
        const QString fileName = QFileInfo(iconPath).fileName();
        if (!content.isEmpty() && QString::fromUtf8(content).trimmed() == fileName) {
            if (mf.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
                mf.close();
            }
        }
    }
    return true;
}

void AccountsWorker::addUser(const QString &userPath)
{
    if (userPath.contains("User0", Qt::CaseInsensitive) || m_userModel->contains(userPath))
        return;

    if(!userPath.contains("/org/deepin/dde/Accounts1"))
        return;

    UserDBusProxy *userInter = new UserDBusProxy(userPath, this);
    User *user = new User(this);

    connect(userInter, &UserDBusProxy::UserNameChanged, user, [=](const QString &name) {
        user->setName(name);
        user->setSecurityLever(getSecUserLeverbyname(name));
        user->setOnline(m_onlineUsers.contains(name));
        user->setIsCurrentUser(name == m_currentUserName);
        checkADUser();
    });

    connect(userInter, &UserDBusProxy::AutomaticLoginChanged, user, &User::setAutoLogin);
    connect(userInter, &UserDBusProxy::QuickLoginChanged, user, &User::setQuickLogin);
    connect(userInter, &UserDBusProxy::IconListChanged, user, &User::setAvatars);
    connect(userInter, &UserDBusProxy::IconFileChanged, user, &User::setCurrentAvatar);
    connect(userInter, &UserDBusProxy::FullNameChanged, user, &User::setFullname);
    connect(userInter, &UserDBusProxy::NoPasswdLoginChanged, user, &User::setNopasswdLogin);
    connect(userInter, &UserDBusProxy::PasswordStatusChanged, user, &User::setPasswordStatus);
    connect(userInter, &UserDBusProxy::CreatedTimeChanged, user, &User::setCreatedTime);
    connect(userInter, &UserDBusProxy::GroupsChanged, user, &User::setGroups);
    connect(userInter, &UserDBusProxy::AccountTypeChanged, user, &User::setUserType);
    connect(userInter, &UserDBusProxy::MaxPasswordAgeChanged, user, &User::setPasswordAge);
    connect(userInter, &UserDBusProxy::GidChanged, user, &User::setGid);

    // 这里直接赋值的话, 由于请求是异步的, 所以一开始会被初始化成乱码,
    // 然后数据正常了以后会额外产生一次变化信号
    // 对于计算当前有多少个管理员有干扰.
    userInter->iconList();
    userInter->groups();
    userInter->iconFile();
    userInter->noPasswdLogin();
    userInter->passwordStatus();
    userInter->createdTime();
    userInter->accountType();
    userInter->maxPasswordAge();
    userInter->IsPasswordExpired();
    userInter->gid();

    user->setId(userPath);
    user->setName(userInter->userName());
    user->setFullname(userInter->fullName());
    user->setAutoLogin(userInter->automaticLogin());
    user->setQuickLogin(userInter->quickLogin());
    user->setAvatars(userInter->iconList());
    user->setCurrentAvatar(userInter->iconFile());
    user->setNopasswdLogin(userInter->noPasswdLogin());
    user->setPasswordStatus(userInter->passwordStatus());
    user->setCreatedTime(userInter->createdTime());
    user->setGroups(userInter->groups());
    user->setUserType(userInter->accountType());
    user->setPasswordAge(userInter->maxPasswordAge());
    user->setGid(userInter->gid());

    m_userInters[user] = userInter;
    m_userModel->addUser(userPath, user);
}

void AccountsWorker::removeUser(const QString &userPath)
{
    for (UserDBusProxy *userInter : m_userInters.values()) {
        if (userInter->path() == userPath) {
            User *user = m_userInters.key(userInter);
            user->deleteLater();

            m_userInters.remove(user);
            m_userModel->removeUser(userPath);

            return;
        }
    }
}

void AccountsWorker::setNopasswdLogin(User *user, const bool nopasswdLogin)
{
    UserDBusProxy *userInter = m_userInters[user];
    Q_ASSERT(userInter);

    QDBusPendingCall call = userInter->EnableNoPasswdLogin(nopasswdLogin);
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [=] {
        if (call.isError()) {
            Q_EMIT user->nopasswdLoginChanged(user->nopasswdLogin());
        }
        QProcess restartLock;
        QStringList restartLockCommand = QStringList { "--user", "restart", "dde-lock.service" };
        restartLock.start("systemctl", restartLockCommand);
        restartLock.waitForFinished(-1);
        watcher->deleteLater();
    });
}

void AccountsWorker::setMaxPasswordAge(User *user, const int maxAge)
{
    UserDBusProxy *userInter = m_userInters[user];
    Q_ASSERT(userInter);

    QDBusPendingCall call = userInter->SetMaxPasswordAge(maxAge);
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [=] {
        if (call.isError()) {
            Q_EMIT user->passwordAgeChanged(user->passwordAge());
        }
        watcher->deleteLater();
    });
}

void AccountsWorker::refreshADDomain()
{
    QProcess *process = new QProcess(this);
    process->start("/opt/pbis/bin/enum-users", QStringList());

    connect(process, &QProcess::readyReadStandardOutput, this, [=] {
        QRegularExpression re("Name:\\s+(\\w+)");
        QRegularExpressionMatch match = re.match(process->readAll());
        m_userModel->setIsJoinADDomain(match.hasMatch());
    });

    connect(process, static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished), process, &QProcess::deleteLater);
}

void AccountsWorker::ADDomainHandle(const QString &server, const QString &admin, const QString &password)
{
    const bool isJoin = m_userModel->isJoinADDomain();
    int exitCode = 0;
    if (isJoin) {
        exitCode = QProcess::execute("pkexec", QStringList() << "/opt/pbis/bin/domainjoin-cli"
                                                             << "leave"
                                                             << "--disable"
                                                             << "ssh");
    } else {
        // for safety, restart lwsmd service before join AD Domain
        QProcess::execute("pkexec", QStringList() << "/bin/systemctl"
                                                  << "restart"
                                                  << "lwsmd");
        exitCode = QProcess::execute("pkexec", QStringList() << "/opt/pbis/bin/domainjoin-cli"
                                                             << "join"
                                                             << "--disable"
                                                             << "ssh" << server << admin << password);
    }

    QString message;

    if (!exitCode) {
        message = isJoin ? tr("Your host was removed from the domain server successfully")
                         : tr("Your host joins the domain server successfully");

        // Additional operation, need to initialize the user's settings
        if (!isJoin) {
            QProcess::execute("pkexec", QStringList() << "/opt/pbis/bin/config"
                                                      << "UserDomainPrefix"
                                                      << "ADS");
            QProcess::execute("pkexec", QStringList() << "/opt/pbis/bin/config"
                                                      << "LoginShellTemplate"
                                                      << "/bin/bash");
        }
        // save config
        QFile file("/etc/deepin/dde-session-ui.conf");
        QFile tmpFile("/tmp/.dde-session-ui.conf");

        if (file.exists() && file.open(QIODevice::Text | QIODevice::ReadOnly)) {
            qDebug() << file.copy("/tmp/.dde-session-ui.conf");
        }
        if (tmpFile.open(QIODevice::Text | QIODevice::ReadWrite)) {
            QSettings setting("/tmp/.dde-session-ui.conf", QSettings::IniFormat);
            setting.setValue("loginPromptInput", !isJoin);
            setting.sync();
            QProcess::execute("pkexec", QStringList() << "cp"
                                                      << "/tmp/.dde-session-ui.conf"
                                                      << "/etc/deepin/dde-session-ui.conf");
            tmpFile.remove();
        }
    } else {
        message = isJoin ? tr("Your host failed to leave the domain server")
                         : tr("Your host failed to join the domain server");
    }

    DDBusSender()
        .service("org.freedesktop.Notifications")
        .path("/org/freedesktop/Notifications")
        .interface("org.freedesktop.Notifications")
        .method("Notify")
        .arg(QString())
        .arg((uint)QDateTime::currentMSecsSinceEpoch())
        .arg(exitCode ? QStringLiteral("dialog-warning") : QStringLiteral("dialog-ok"))
        .arg(tr("AD domain settings"))
        .arg(message)
        .arg(QStringList())
        .arg(QVariantMap())
        .arg((int)0)
        .call();

    refreshADDomain();
}

void AccountsWorker::updateUserOnlineStatus(const QList<QDBusObjectPath> &paths)
{
    m_onlineUsers.clear();
    m_userModel->SetOnlineUsers(QStringList());

    for (const QDBusObjectPath &path : paths) {
        QDBusInterface sessionInter("org.freedesktop.DisplayManager",
                                    path.path(),
                                    "org.freedesktop.DisplayManager.Session",
                                    QDBusConnection::systemBus());

        m_onlineUsers << qvariant_cast<QString>(sessionInter.property("UserName"));
    }

    for (User *user : m_userModel->userList()) {
        user->setOnline(m_onlineUsers.contains(user->name()));
    }

    m_userModel->SetOnlineUsers(m_onlineUsers);

    checkADUser();
}

QStringList AccountsWorker::remoteUserIds() const
{
    return m_remoteUserIds.values();
}

void AccountsWorker::updateRemoteUsers()
{
    const auto generation = ++m_remoteQueryGeneration;
    const auto bus = QDBusConnection::systemBus();
    auto request = QDBusMessage::createMethodCall(kLoginService, kLoginManagerPath, kLoginManagerInterface,
                                                 QStringLiteral("ListSessions"));
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(request), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, bus, generation](QDBusPendingCallWatcher *watch) {
        const auto reply = watch->reply();
        watch->deleteLater();
        if (generation != m_remoteQueryGeneration || reply.type() != QDBusMessage::ReplyMessage)
            return;

        const auto argument = reply.arguments().value(0);
        if (!argument.canConvert<QDBusArgument>())
            return;
        const auto sessions = argument.value<QDBusArgument>();
        QHash<QString, uint> sessionUids;
        sessions.beginArray();
        while (!sessions.atEnd()) {
            QString sessionId, userName, seat;
            uint uid = 0;
            QDBusObjectPath path;
            sessions.beginStructure();
            sessions >> sessionId >> uid >> userName >> seat >> path;
            sessions.endStructure();
            sessionUids.insert(path.path(), uid);
        }
        sessions.endArray();

        struct RemoteQuery {
            qsizetype pending;
            QSet<QString> userIds;
        };
        auto query = QSharedPointer<RemoteQuery>::create();
        query->pending = sessionUids.size();
        const auto publish = [this, query, generation] {
            if (generation != m_remoteQueryGeneration || m_remoteUserIds == query->userIds)
                return;
            m_remoteUserIds = query->userIds;
            Q_EMIT remoteUserIdsChanged();
        };
        if (sessionUids.isEmpty()) {
            publish();
            return;
        }

        for (auto it = sessionUids.cbegin(); it != sessionUids.cend(); ++it) {
            auto properties = QDBusMessage::createMethodCall(kLoginService, it.key(),
                                                            QStringLiteral("org.freedesktop.DBus.Properties"),
                                                            QStringLiteral("GetAll"));
            properties << kLoginSessionInterface;
            auto *sessionWatcher = new QDBusPendingCallWatcher(bus.asyncCall(properties), this);
            connect(sessionWatcher, &QDBusPendingCallWatcher::finished, this,
                    [query, publish, uid = it.value()](QDBusPendingCallWatcher *watch) {
                const QDBusPendingReply<QVariantMap> result = *watch;
                watch->deleteLater();
                if (result.isValid()) {
                    const auto values = result.value();
                    const auto type = values.value(QStringLiteral("Type")).toString();
                    if ((type == QLatin1String("x11") || type == QLatin1String("wayland") || type == QLatin1String("mir"))
                        && values.value(QStringLiteral("State")).toString() != QLatin1String("closing")
                        && values.value(QStringLiteral("Remote")).toBool()) {
                        query->userIds.insert(QStringLiteral("/org/deepin/dde/Accounts1/User%1").arg(uid));
                    }
                }
                if (--query->pending == 0)
                    publish();
            });
        }
    });
}

void AccountsWorker::checkADUser()
{
    // AD User is not in native user list, but session list have it.
    bool isADUser = false;

    QStringList userList;

    for (User *user : m_userModel->userList()) {
        userList << user->name();
    }

    for (const QString &u : m_onlineUsers) {
        if (!userList.contains(u)) {
            isADUser = true;
            break;
        }
    }

    m_userModel->setADUserLogind(isADUser);
}

CreationResult *AccountsWorker::createAccountInternal(const User *user)
{
    CreationResult *result = new CreationResult;

    // validate username
    QDBusPendingReply<bool, QString, int> reply = m_accountsInter->IsUsernameValid(user->name());
    reply.waitForFinished();
    if (reply.isError()) {
        result->setType(CreationResult::UserNameError);
        result->setMessage(reply.error().message());

        return result;
    }
    bool validation = reply.argumentAt(0).toBool();
    if (!validation) {
        result->setType(CreationResult::UserNameError);
        result->setMessage(dgettext("dde-daemon", reply.argumentAt(1).toString().toUtf8().data()));
        return result;
    }

    // validate password
    if (user->password() != user->repeatPassword()) {
        result->setType(CreationResult::PasswordMatchError);
        result->setMessage(tr("Password not match"));
        return result;
    }

    Authority::Result authenticationResult;
    authenticationResult = Authority::instance()->checkAuthorizationSync("org.deepin.dde.accounts.user-administration", UnixProcessSubject(getpid()),
                                                           Authority::AllowUserInteraction);

    if (Authority::Result::Yes != authenticationResult) {
        result->setType(CreationResult::Canceled);
        return result;
    }

    // default FullName is empty string
    QDBusObjectPath path;
    QDBusPendingReply<QDBusObjectPath> createReply = m_accountsInter->CreateUser(user->name(), user->fullname(), user->userType());
    createReply.waitForFinished();
    if (createReply.isError()) {
        /* 这里由后端保证出错时一定有错误信息返回，如果没有错误信息，就默认用户在认证时点了取消 */
        result->setType(createReply.error().message().isEmpty() ? CreationResult::Canceled : CreationResult::UnknownError);
        result->setMessage(createReply.error().message());
        return result;
    } else {
        path = createReply.argumentAt<0>();
    }
    const QString userPath = path.path();

    UserDBusProxy *userDBus = new UserDBusProxy(userPath, this);
    if (!userDBus->interface()->isValid()) {
        result->setType(CreationResult::UnknownError);
        result->setMessage("user dbus is still not valid.");

        return result;
    }

    //TODO(hualet): better to check all the call results.
    bool sifResult = !userDBus->SetIconFile(user->currentAvatar()).isError();
    bool spResult = !userDBus->SetPassword(cryptUserPassword(user->password())).isError();
    bool groupResult = true;
    bool passwordHintResult = true;
    if (DSysInfo::UosServer == DSysInfo::uosType() && !user->groups().isEmpty()) {
        groupResult = !userDBus->SetGroups(user->groups()).isError();
    }
    passwordHintResult = !userDBus->SetPasswordHint(user->passwordHint()).isError();

    if (!sifResult || !spResult || !groupResult || !passwordHintResult) {
        result->setType(CreationResult::UnknownError);
        if (!sifResult)
            result->setMessage("set icon file for new created user failed.");
        if (!spResult)
            result->setMessage("set password for new created user failed");
        if (!groupResult)
            result->setMessage("set group for new created user failed");
        return result;
    }

    // Store the security questions collected on the creation page. A failure
    // here must not fail the account creation itself.
    const QList<SecretQuestionItem> securityQuestions = user->securityQuestions();
    if (!securityQuestions.isEmpty()) {
        const QByteArray data = serializeSecurityQuestions(securityQuestions);

        int rawFd = memfd_create("sq-payload", MFD_CLOEXEC);
        if (rawFd != -1) {
            if (write(rawFd, data.constData(), static_cast<size_t>(data.size())) == -1
                || lseek(rawFd, 0, SEEK_SET) == -1) {
                close(rawFd);
                qWarning() << "Set security questions failed, write error, errno:" << errno;
            } else {
                QDBusUnixFileDescriptor dbusFd(rawFd);
                QDBusPendingReply<> sqReply = userDBus->SetSecretQuestions(dbusFd);
                close(rawFd);
                // This runs in the worker thread, so waiting does not block the UI.
                sqReply.waitForFinished();
                if (sqReply.isError()) {
                    qWarning() << "Set security questions for new user failed:"
                               << sqReply.error().message();
                }
            }
        } else {
            qWarning() << "Set security questions for new user failed, memfd_create error, errno:" << errno;
        }
    }

    return result;
}

QString AccountsWorker::tryEncryptPassword(const QString &password, const QString &algorithm)
{
    // 获取算法对应的 salt 前缀
    QString saltPrefix = getAlgorithmPrefix(algorithm);
    if (saltPrefix.isEmpty()) {
        return QString();  // 不支持的算法
    }
    
    // 使用 crypt_gensalt_rn 生成 salt setting（线程安全版本）
    // 这个函数会为每种算法自动生成正确格式的 salt
    char output[CRYPT_GENSALT_OUTPUT_SIZE];
    char *setting = crypt_gensalt_rn(saltPrefix.toLatin1().data(), 0, nullptr, 0, 
                                     output, sizeof(output));
    
    if (setting == nullptr || setting[0] == '*') {
        qWarning() << "Failed to generate salt for algorithm:" << algorithm
                   << "(crypt_gensalt_rn returned" << (setting == nullptr ? "nullptr" : "invalid setting")
                   << ", errno:" << errno << ")";
        return QString();
    }

    // 调用 crypt 函数进行加密
    char *result = crypt(password.toUtf8().data(), setting);
    
    // 检查加密是否成功
    // 根据 man crypt 文档：
    // 1. 返回 nullptr 表示失败
    // 2. 返回以 '*' 开头的字符串也表示失败（无效哈希）
    if (result == nullptr || result[0] == '*') {
        qWarning() << "Password encryption failed with algorithm:" << algorithm 
                   << "(crypt returned" << (result == nullptr ? "nullptr" : "invalid hash starting with '*'")
                   << ", errno:" << errno << ")";
        return QString();  // 加密失败
    }
    
    qDebug() << "Password encryption succeeded with algorithm:" << algorithm;
    return QString(result);
}

QString AccountsWorker::cryptUserPassword(const QString &password)
{
    // 从 dconfig 获取加密算法，如果获取失败或不存在则默认为 sm3
    QString algorithm = "sm3";
    if (m_daemonAccountCfg && m_daemonAccountCfg->isValid()) {
        algorithm = m_daemonAccountCfg->value("passwordEncryptionAlgorithm", "sm3").toString();
        if (algorithm.isEmpty()) {
            algorithm = "sm3";
        }
    }

    // 尝试使用配置的算法加密
    QString encrypted = tryEncryptPassword(password, algorithm);
    if (!encrypted.isEmpty()) {
        return encrypted;
    }

    // 如果配置的算法失败，按优先级顺序遍历所有支持的算法重试
    qWarning() << "Password encryption failed with configured algorithm:" << algorithm 
               << ", trying fallback algorithms...";
    
    for (const auto &pair : kPasswordAlgorithmPrefixes) {
        const QString &fallbackAlg = pair.first;
        
        // 跳过已经尝试过的算法
        if (fallbackAlg.toLower() == algorithm.toLower()) {
            continue;
        }
        
        encrypted = tryEncryptPassword(password, fallbackAlg);
        if (!encrypted.isEmpty()) {
            qWarning() << "Password encryption succeeded with fallback algorithm:" << fallbackAlg;
            return encrypted;
        }
    }
    
    // 所有算法都失败
    qCritical() << "Password encryption failed with all supported algorithms!";
    return QString();
}

BindCheckResult AccountsWorker::checkLocalBind(const QString &uosid, const QString &uuid)
{
    BindCheckResult result;
    const auto &ret = m_syncInter->LocalBindCheck(uosid, uuid);
    if (!ret.isEmpty())
        result.ubid = ret;
    else
        result.error = m_syncInter->lastError();
    return result;
}

void AccountsWorker::playSystemSound(int soundType)
{
    DDesktopServices::playSystemSoundEffect(static_cast<DDesktopServices::SystemSoundEffect>(soundType));
}

QString AccountsWorker::saveCustomAvatar(const QString &tempFile, const QString &originalFile)
{
    const QString appCacheDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (appCacheDir.isEmpty()) {
        return QString();
    }

    const QString avatarsDir = appCacheDir + QDir::separator() + "avatars";
    QDir().mkpath(avatarsDir);

    QString targetFile;
    bool replacingExisting = false;
    if (!originalFile.isEmpty()) {
        QFileInfo origInfo(originalFile);
        const QString origAbs = QFileInfo(QUrl(originalFile).toLocalFile()).absoluteFilePath();
        if (origAbs.startsWith(avatarsDir + QDir::separator())) {
            targetFile = avatarsDir + QDir::separator() + QFileInfo(origAbs).fileName();
            replacingExisting = true;
        }
    }
    if (targetFile.isEmpty()) {
        const QString baseName = QString::number(QDateTime::currentMSecsSinceEpoch());
        targetFile = avatarsDir + QDir::separator() + baseName + ".png";
    }

    QStringList files = QDir(avatarsDir).entryList(QStringList() << "*.png" << "*.jpg" << "*.jpeg" << "*.bmp",
                                                   QDir::Files, QDir::Time /* newest first */);
    if (files.size() == 4 && !replacingExisting) {
        QString currentName;
        QFile mf(avatarsDir + QDir::separator() + "current");
        if (mf.exists() && mf.open(QIODevice::ReadOnly | QIODevice::Text)) {
            currentName = QString::fromUtf8(mf.readAll()).trimmed();
            mf.close();
        }
        int oldestIndex = files.size() - 1;
        int candidateIndex = oldestIndex;
        if (!currentName.isEmpty() && files.at(oldestIndex) == currentName && files.size() >= 2) {
            candidateIndex = files.size() - 2;
        }
        const QString toDelete = files.at(candidateIndex);
        QFile::remove(avatarsDir + QDir::separator() + toDelete);
    }

    const QString tempAbs = tempFile.startsWith("file:") ? QUrl(tempFile).toLocalFile() : QFileInfo(tempFile).absoluteFilePath();
    if (QFileInfo(tempAbs).absoluteFilePath() == QFileInfo(targetFile).absoluteFilePath()) {
        return QUrl::fromLocalFile(targetFile).toString();
    }

    if (QFile::exists(targetFile)) {
        QFile::remove(targetFile);
    }
    bool ok = QFile::copy(tempAbs, targetFile);
    if (!ok) {
        ok = QFile::rename(tempAbs, targetFile);
        if (!ok) {
            return QString();
        }
    }

    if (replacingExisting) {
        const QString markerFile = avatarsDir + QDir::separator() + "current";
        QFile mf(markerFile);
        if (mf.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
            const QString fileName = QFileInfo(targetFile).fileName();
            mf.write(fileName.toUtf8());
            mf.close();
        }
    }

    return QUrl::fromLocalFile(targetFile).toString();
}
