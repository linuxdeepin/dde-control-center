//SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
//SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <DDBusInterface>
#include <QDBusPendingReply>
#include <QHash>
#include <QVariant>

class QDBusPendingCallWatcher;

namespace dccV25 {

class AccountsUserDBusProxy : public QObject
{
    Q_OBJECT

public:
    explicit AccountsUserDBusProxy(uint uid, QObject *parent = nullptr);
    QDBusPendingReply<> SetFaceAutoUnlock(bool enabled);

Q_SIGNALS:
    // An invalid value indicates that the property is unavailable.
    void GroupsChanged(const QVariant &value);
    void FaceAutoUnlockChanged(const QVariant &value);

private Q_SLOTS:
    void onPropertiesChanged(const QString &interface, const QVariantMap &changed);

private:
    void refreshProperties();
    void requestProperty(const QString &key);
    void publishProperty(const QString &key, const QVariant &value);

    Dtk::Core::DDBusInterface m_userInterface;
    QHash<QString, QDBusPendingCallWatcher *> m_pendingReads;
};

} // namespace dccV25
