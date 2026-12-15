// SPDX-FileCopyrightText: 2024 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef ACCOUNTSCONTROLLER_H
#define ACCOUNTSCONTROLLER_H

#include "usermodel.h"
#include "accountsworker.h"
#include "creationresult.h"

#include <QObject>
#include <QSortFilterProxyModel>
#include <QHash>
#include <QSet>
#include <QtQml/qqml.h>

namespace dccV25 {

class AccountsController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString currentUserName READ currentUserName NOTIFY currentUserNameChanged FINAL)
    Q_PROPERTY(QStringList userIdList READ userIdList NOTIFY userIdListChanged FINAL)
    Q_PROPERTY(QStringList onlineUserList READ onlineUserList NOTIFY onlineUserListChanged FINAL)
    Q_PROPERTY(QStringList remoteUserIds READ remoteUserIds NOTIFY remoteUserIdsChanged FINAL)
    Q_PROPERTY(bool isQuickLoginVisible READ isQuickLoginVisible NOTIFY quickLoginVisibleChanged FINAL)
    Q_PROPERTY(bool loginSettingsEnabled READ loginSettingsEnabled NOTIFY loginSettingsEnabledChanged FINAL)
    Q_PROPERTY(bool domainUserModifyPasswordEnable READ domainUserModifyPasswordEnable NOTIFY domainUserModifyPasswordEnableChanged FINAL)
    Q_PROPERTY(bool hideUserlistForNonadmin READ hideUserlistForNonadmin NOTIFY hideUserlistForNonadminChanged FINAL)
    Q_PROPERTY(QString securityQuestionsStatus READ securityQuestionsStatus NOTIFY securityQuestionsStatusChanged FINAL)
    Q_PROPERTY(bool hasSecretKeyInterface READ hasSecretKeyInterface NOTIFY hasSecretKeyInterfaceChanged FINAL)
public:
    explicit AccountsController(QObject *parent = nullptr);
    virtual ~AccountsController();

    QString currentUserName() const;
    QStringList userIdList() const;
    QStringList onlineUserList() const;
    QStringList remoteUserIds() const;

public slots:
    QString currentUserId() const;
    bool curUserIsSysAdmin() const;

    QString avatar(const QString &id) const;
    void setAvatar(const QString &id, const QString &url);
    QStringList avatars(const QString &id, const QString &filter, const QString &section);
    QString saveCustomAvatar(const QString &id, const QString &tempFile, const QString &originalFile = QString());
    QString userName(const QString &id) const;
    QString fullName(const QString &id) const;
    void setFullname(const QString &id, const QString &name);
    int userType(const QString &id) const;
    void setUserType(const QString &id, int index);
    QString userTypeName(const QString &id) const;
    QStringList userTypes(bool createUser = false) const;
    bool isDeleteAble(const QString &id) const;

    bool isAutoLoginVisable() const;
    bool loginSettingsEnabled() const;
    bool autoLogin(const QString &id) const;
    void setAutoLogin(const QString &id, const bool enable);
    QString getOtherUserAutoLogin() const;
    bool isQuickLoginVisible() const;
    bool domainUserModifyPasswordEnable() const;
    bool isDomainUser(const QString &id) const;
    bool hideUserlistForNonadmin() const;
    bool quickLogin(const QString &id) const;
    void setQuickLogin(const QString &id, const bool enable);
    bool isNoPassWordLoginVisable() const;
    bool nopasswdLogin(const QString &id);
    void setNopasswdLogin(const QString &id, const bool enable);
    bool isOnline(const QString &id);
    bool needShowGroups();

    QStringList allGroups() const;
    QStringList groups(const QString &id);
    void updateGroups(const QString &id);
    void updateAllGroups();
    void setGroup(const QString &id, const QString &group, bool on);
    bool groupContains(const QString &id, const QString &name) const;
    bool groupEnabled(const QString &id, const QString &name) const;
    bool groupEditAble(const QString &id, const QString &name) const;
    bool groupExists(const QString &name) const;
    void createGroup(const QString &name);
    void deleteGroup(const QString &name);
    void modifyGroup(const QString &oldName, const QString &newName);

    void addUser(const QVariantMap &userInfo);
    void removeUser(const QString &id, const bool deleteHome);
    void setPassword(const QString &id, const QVariantMap &info);
    void setPasswordHint(const QString &id, const QString &pwdHint);
    int passwordAge(const QString &id) const;
    void setPasswordAge(const QString &id, const int age);

    QSortFilterProxyModel *avatarFilterModel();
    QAbstractListModel *avatarTypesModel();
    QAbstractListModel *accountsModel();
    QAbstractItemModel *groupsModel(const QString &id);

    int passwordLevel(const QString &pwd);
    QString checkUsername(const QString &name);
    QString checkFullname(const QString &name);
    QString checkPassword(const QString &name, const QString &pwd);
    // Used by UI realtime validation (no safety-page popup side effects).
    QString checkPasswordSilently(const QString &name, const QString &pwd);
    QVariantMap checkPasswordResult(int code, const QString &msg, const QString &name, const QString &pwd);
    QVariantMap parseDomainPasswordError(const QString &msg);
    void showDefender();
    void playSystemSound(int soundType);

    void updateSingleUserGroups(const QString &id);

    QString customAvatarFromCache() const;
    void deleteUserIcon(const QString &id, const QString &iconFile);
    void cleanupTempPreviewFiles(const QStringList &files);

    // Security question password reset backend.
    bool requestSecurityQuestionsAuth();
    void cancelSecurityQuestions();
    void setSecurityQuestions(const QString &id, const QVariantList &questions);
    void asyncSecurityQuestionsCheck(const QString &id);
    bool hasSecretKeyInterface() const;
    QString encryptSecurityAnswer(const QString &answer);
    // DConfig securityQuestions state: Enabled / Disabled / Hidden.
    QString securityQuestionsStatus() const;

signals:
    void currentUserNameChanged();
    void userIdListChanged();
    void userRemoved(const QString &userId);
    void onlineUserListChanged();
    void remoteUserIdsChanged();
    void avatarChanged(const QString &userId, const QString &avatar);
    void customAvatarListChanged(const QString &userId);
    void userTypeChanged(const QString &userId, const int userType);
    void fullnameChanged(const QString &userId, const QString &fullname);
    void autoLoginChanged(const QString &userId, bool enable);
    void loginSettingsEnabledChanged();
    void quickLoginChanged(const QString &userId, bool enable);
    void nopasswdLoginChanged(const QString &userId, bool enable);
    void passwordAgeChanged(const QString &userId, const int age);
    void passwordModifyFinished(const QString &userId, const int exitCode, const bool domainUser, const QString &msg);
    void groupsChanged(const QString &userId, const QStringList &groups);
    void groupsUpdate(); // create/delete/modify
    void groupsUpdateFailed(const QString &groupName);
    void requestCreateGroup(const QString &userId);
    void requestClearEmptyGroup(const QString &userId);
    void showSafetyPage(const QString &errorTips);
    void accountCreationFinished(CreationResult::ResultType resultType, const QString &message);
    void quickLoginVisibleChanged();
    void domainUserModifyPasswordEnableChanged();
    void hideUserlistForNonadminChanged();
    void securityQuestionsAuthFinished(bool success, const QString &error);
    void securityQuestionsSetFinished(const QString &error);
    void securityQuestionsCheckReplied(const QString &userId, const QVariantList &questions);
    void hasSecretKeyInterfaceChanged(bool available);
    void securityQuestionsStatusChanged();
protected:
    bool isSystemAdmin(const User *user) const;
    int adminCount() const;
    void checkPwdLimitLevel(int lvl);

private:
    QList<SecretQuestionItem> convertSecurityQuestions(const QVariantList &questions) const;

private:
    AccountsWorker *m_worker = nullptr;
    UserModel      *m_model = nullptr;
    QSortFilterProxyModel *m_avatarFilterModel = nullptr;
    QAbstractListModel    *m_avatarTypesModel = nullptr;
    QAbstractListModel    *m_accountsModel = nullptr;
    QHash<QString, QStringList> m_groups;
    QAbstractItemModel    *m_groupsModel = nullptr;
    bool m_isCreatingUser = false;
};

}

#endif // ACCOUNTSCONTROLLER_H
