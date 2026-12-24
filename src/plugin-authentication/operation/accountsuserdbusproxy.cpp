//SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
//SPDX-License-Identifier: GPL-3.0-or-later

#include "accountsuserdbusproxy.h"

#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

namespace dccV25 {
namespace {

const QString accountsService = QStringLiteral("org.deepin.dde.Accounts1");
const QString userInterface = QStringLiteral("org.deepin.dde.Accounts1.User");
const QString propertiesInterface = QStringLiteral("org.freedesktop.DBus.Properties");
const QString userGroupsKey = QStringLiteral("Groups");
const QString faceAutoUnlockKey = QStringLiteral("FaceAutoUnlock");

// Each property has a corresponding <PropertyName>Changed(QVariant) signal.
const QStringList watchedProperties{userGroupsKey, faceAutoUnlockKey};

} // namespace

AccountsUserDBusProxy::AccountsUserDBusProxy(uint uid, QObject *parent)
    : QObject(parent)
    , m_userInterface(accountsService, QStringLiteral("/org/deepin/dde/Accounts1/User%1").arg(uid),
                      userInterface, QDBusConnection::systemBus())
{
    auto dbusConnection = m_userInterface.connection();
    dbusConnection.connect(accountsService, m_userInterface.path(), propertiesInterface, "PropertiesChanged",
                           this, SLOT(onPropertiesChanged(QString,QVariantMap)));

    refreshProperties();
}

void AccountsUserDBusProxy::refreshProperties()
{
    for (const auto &key : watchedProperties)
        requestProperty(key);
}

void AccountsUserDBusProxy::requestProperty(const QString &key)
{
    auto request = QDBusMessage::createMethodCall(accountsService, m_userInterface.path(), propertiesInterface, "Get");
    request << userInterface << key;
    auto *call = new QDBusPendingCallWatcher(m_userInterface.connection().asyncCall(request), this);
    m_pendingReads.insert(key, call);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, key](QDBusPendingCallWatcher *watcher) {
        watcher->deleteLater();
        if (m_pendingReads.value(key) != watcher)
            return;

        const QDBusPendingReply<QDBusVariant> reply = *watcher;
        publishProperty(key, reply.isError() ? QVariant() : reply.value().variant());
    });
}

void AccountsUserDBusProxy::onPropertiesChanged(const QString &interface, const QVariantMap &changed)
{
    if (interface != userInterface)
        return;

    for (const auto &key : watchedProperties) {
        const auto value = changed.constFind(key);
        if (value != changed.cend())
            publishProperty(key, value.value());
    }
}

void AccountsUserDBusProxy::publishProperty(const QString &key, const QVariant &value)
{
    // A newer value invalidates only the pending read for this property.
    m_pendingReads.remove(key);
    const auto signalName = key.toLatin1() + "Changed";
    QMetaObject::invokeMethod(this, signalName.constData(), Qt::DirectConnection, Q_ARG(QVariant, value));
}

QDBusPendingReply<> AccountsUserDBusProxy::SetFaceAutoUnlock(bool enabled)
{
    return m_userInterface.asyncCallWithArgumentList(QStringLiteral("SetFaceAutoUnlock"), {QVariant::fromValue(enabled)});
}

} // namespace dccV25
