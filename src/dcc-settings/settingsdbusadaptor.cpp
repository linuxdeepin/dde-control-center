// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
#include "settingsdbusadaptor.h"

#include "settingsdatabroker.h"

using namespace dccSettings;

SettingsDBusAdaptor::SettingsDBusAdaptor(SettingsDataBroker *parent)
    : QDBusAbstractAdaptor(parent)
{
    connect(parent, &SettingsDataBroker::modulePropertiesChanged,
            this, &SettingsDBusAdaptor::PropertiesChanged);
}

QVariantMap SettingsDBusAdaptor::Get(const QString &module, const QVariantMap &param)
{
    auto *broker = qobject_cast<SettingsDataBroker *>(QObject::parent());
    return broker ? broker->get(module, param) : QVariantMap();
}

QVariantMap SettingsDBusAdaptor::Set(const QString &module, const QVariantMap &param)
{
    auto *broker = qobject_cast<SettingsDataBroker *>(QObject::parent());
    return broker ? broker->set(module, param) : QVariantMap();
}

#include "settingsdbusadaptor.moc"
