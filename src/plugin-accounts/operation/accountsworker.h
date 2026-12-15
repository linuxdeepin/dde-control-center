//SPDX-FileCopyrightText: 2018 - 2026 UnionTech Software Technology Co., Ltd.
//
//SPDX-License-Identifier: GPL-3.0-or-later
#ifndef ACCOUNTSWORKER_H
#define ACCOUNTSWORKER_H

#include "usermodel.h"
#include "creationresult.h"

#include <QObject>
#include <QDBusPendingReply>
#include <QMap>
#include <QSet>
#include <DConfig>

#define SECURITY_QUESTIONS_ERROR_COUNT 1

class AccountsDBusProxy;
class UserDBusProxy;
class SyncDBusProxy;
class SecurityDBusProxy;

namespace dccV25 {

class User;

struct BindCheckResult {
    QString ubid = "";
    QString error = "";
};

class AccountsWorker : public QObject
{
    Q_OBJECT

public:
    enum class OperateType {
        Delete,
        Create,
        Modify
    };

    explicit AccountsWorker(UserModel * userList, QObject *parent = nullptr);

    Q_INVOKABLE void active();
    QStringList remoteUserIds() const;
    QString getCurrentUserName();
    void updateGroupinfo();
    QDBusPendingReply<bool, QString, int> isUsernameValid(const QString &name);
    QString saveCustomAvatar(const QString &tempFile, const QString &originalFile = QString());
    // 解析域账号改密错误，返回标题、正文及富文本标记，无法解析时返回空映射。
    QVariantMap parseDomainPasswordError(const QString &msg);

Q_SIGNALS:
    void remoteUserIdsChanged();
    void accountCreationFinished(CreationResult *result) const;
    void accountFullNameChangeFinished() const;
    void requestMainWindowEnabled(const bool isEnabled) const;
    void localBindUbid(const QString &ubid);
    void localBindError(const QString &error);
    void showSafetyPage(const QString &errorTips);
    void updateGroupFinished(OperateType operation, bool successfully, const QString& groupName = QString());
    void updateGroupFailed(const QString& groupName = QString());
    void createGroupFailed(const QString& groupName = QString());
    void checkAuthSuccess(const QString &action);
    void checkAuthError(const QString &error, const QString &action);
    void hasSecretKeyInterfaceAvailable(bool available);
    void securityQuestionsStatusChanged();
public Q_SLOTS:
    void randomUserIcon(User *user);
    void createAccount(const User *user);

    void setAvatar(User *user, const QString &iconPath);
    void setFullname(User *user, const QString &fullname);
    void deleteAccount(User *user, const bool deleteHome);
    void setAutoLogin(User *user, const bool autoLogin);
    void setQuickLogin(User *user, const bool quickLogin);
    void setAdministrator(User *user, const bool asAdministrator);
    void onUserListChanged(const QStringList &userList);
    void onGroupListChanged(const QStringList &groupList);
    void setPassword(User *user, const QString &oldpwd, const QString &passwd, const QString &repeatPasswd,  const bool needResule = true);
    void resetPassword(User *user, const QString &password);
    bool deleteUserIcon(User *user, const QString &iconPath);
    void setNopasswdLogin(User *user, const bool nopasswdLogin);
    void setMaxPasswordAge(User *user, const int maxAge);
    void loadUserList();
    void getUOSID(QString &uosid);
    void getUUID(QString &uuid);
    void localBindCheck(User *user, const QString &uosid, const QString &uuid);
    void startResetPasswordExec(User *user);
    void asyncSecurityQuestionsCheck(User *user);
    void refreshADDomain();
    void ADDomainHandle(const QString &server, const QString &admin, const QString &password);
    void addUser(const QString &userPath);
    void removeUser(const QString &userPath);
    void setGroups(User *user, const QStringList &usrGroups);
    void setPasswordHint(User *user, const QString &passwordHint);
    void setSecurityQuestions(User *user, const QList<SecretQuestionItem> &securityQuestions);
    bool requestSecurityQuestionsAuth();
    void cancelSecurityQuestions();
    void checkHasSecretKeyInterface();
    bool hasSecretKeyInterface() const;
    // Encrypt a security question answer with the configured password algorithm.
    QString encryptSecurityAnswer(const QString &answer) { return cryptUserPassword(answer); }
    void deleteGroup(const QString &group);
    void createGroup(const QString &group, uint32_t gid, bool isSystem);
    void modifyGroup(const QString &oldGroup, const QString &newGroup, uint32_t gid);
    void getGroupInfoByName(const QString &groupName, QString &resInfoJson);

    bool hasOpenSecurity();
    SecurityLever getSecUserLeverbyname(QString userName);
    QString securityQuestionsStatus() const;
    void checkPwdLimitLevel(int level);
    void showDefender();
    void playSystemSound(int soundType);

private Q_SLOTS:
    void updateUserOnlineStatus(const QList<QDBusObjectPath> &paths);
    void updateRemoteUsers();
    void getAllGroups();
    void getAllGroupsResult(QDBusPendingCallWatcher *watch);
    void getPresetGroups();
    void getPresetGroupsResult(QDBusPendingCallWatcher *watch);
    void checkADUser();

private:
    void updateHideUserlistForNonadmin();
    void updateDomainUserModifyPasswordEnable();
    void updateLoginSettingsEnabled();
    bool getAccountBoolConfig(const QString &key) const;
    UserDBusProxy *userInter(const QString &userName) const;
    CreationResult *createAccountInternal(const User *user);
    QString cryptUserPassword(const QString &password);
    QString tryEncryptPassword(const QString &password, const QString &algorithm);
    BindCheckResult checkLocalBind(const QString &uosid, const QString &uuid);
    // 检查网络连接状态，不保证 AD 服务可达。
    bool getNetworkState();
    // 加载系统语言对应的外部 AD 翻译文件。
    QMap<QString, QString> getLocalXmlTranslations();
    // 匹配 AD 翻译，未匹配时返回原文。
    QString getTranslation(const QString &content);

private:
    AccountsDBusProxy *m_accountsInter;
    UserDBusProxy *m_userQInter;
    SyncDBusProxy *m_syncInter;
    SecurityDBusProxy *m_securityInter;
    QMap<User *, UserDBusProxy *> m_userInters;
    QString m_currentUserName;
    QStringList m_onlineUsers;
    QSet<QString> m_remoteUserIds;
    quint64 m_remoteQueryGeneration = 0;
    UserModel *m_userModel;
    Dtk::Core::DConfig *m_daemonAccountCfg;
    Dtk::Core::DConfig *m_accountCfg;
    Dtk::Core::DConfig *m_sessionUiCfg;
    QMap<QString, QString> m_adDomainErrorDetailMap;
    // Write end of the pipe handed to SetSecretQuestions while a security
    // question dialog is open; -1 when no session is pending.
    int m_sqWriteFd = -1;
    // Whether a SetSecretQuestions authentication request is in flight.
    bool m_sqAuthPending = false;
    // Incremented to invalidate callbacks of cancelled/superseded requests.
    quint64 m_sqAuthRequestId = 0;
    // Whether the daemon exposes HasSecretKey, i.e. supports security
    // question based password reset.
    bool m_hasSecretKeyInterface = true;
};

}   // namespace dccV25

#endif // ACCOUNTSWORKER_H
