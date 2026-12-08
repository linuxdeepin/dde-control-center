//SPDX-FileCopyrightText: 2018 - 2026 UnionTech Software Technology Co., Ltd.
//
//SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PERSIONALIZATIONINTERFACE_H
#define PERSIONALIZATIONINTERFACE_H

#include "dccfactory.h"

#include <QAbstractItemModel>
#include <QVariantMap>

#include "personalizationworker.h"
#include "personalizationmodel.h"

class PersonalizationInterface : public QObject
{
    Q_OBJECT
    Q_PROPERTY(PersonalizationModel *model MEMBER m_model CONSTANT)
    Q_PROPERTY(PersonalizationWorker *worker MEMBER m_work CONSTANT)
    Q_PROPERTY(bool pickerAvailable READ isPickerAvailable CONSTANT)

public:
    explicit PersonalizationInterface(QObject *parent = nullptr);
    // v2 工厂接口：由 DCC_FULL_FACTORY_CLASS 转发
    static void initialized();
    void active();
    void deactive();
    dccV25::DataReply get(const QVariantMap &param, const QString &caller);
    dccV25::DataReply set(const QVariantMap &param, const QString &caller);

    bool isPickerAvailable() const { return m_pickerAvailable; }
    Q_INVOKABLE QString platformName();
    Q_INVOKABLE void handleCmdParam(PersonalizationExport::ModuleType type, const QString &cmdParam);
    QStringList screenNames() const;
    QString defaultWallpaperScreen() const;
    QString currentThemeType() const;
    Q_INVOKABLE void startPicker();


private:
    bool checkPickerService();

private Q_SLOTS:
    void onPickerColorPicked(const QString &uuid, const QString &colorName);

signals:
    void colorPicked(const QString &color);
    void pickerError(const QString &error);
    void propertiesChanged(const QVariantMap &properties);
    void dataReady();

private:

    PersonalizationModel *m_model;
    PersonalizationWorker *m_work;
    QString m_pickerId;
    bool m_pickerAvailable;
    bool m_dataActive = false;
    bool m_listsReady = false;
    bool m_sysListLoaded = false;
    bool m_solidListLoaded = false;
    QString m_activeColorPair;
};

#endif // PERSIONALIZATIONINTERFACE_H
