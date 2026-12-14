//SPDX-FileCopyrightText: 2024 - 2026 UnionTech Software Technology Co., Ltd.
//
//SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "operation/personalizationexport.hpp"
#include "operation/personalizationworker.h"

class X11Worker : public PersonalizationWorker
{
    Q_OBJECT
public:
    X11Worker(PersonalizationModel *model, QObject *parent = nullptr);
    void active() override;

public Q_SLOTS:
    void setTitleBarHeight(int value) override;
    void setGlobalMenu(bool value) override;
    void setWindowEffect(int value) override;
    void setMovedWindowOpacity(bool value) override;
    void setMiniEffect(int effect) override;
    virtual void setWallpaperForMonitor(const QString &screen, const QString &url, PersonalizationExport::WallpaperSetOption option, PersonalizationExport::WallpaperSetType type = PersonalizationExport::Type_Image) override;
    void setBackgroundForMonitor(const QString &screenName, const QString &url, PersonalizationExport::WallpaperSetType type = PersonalizationExport::Type_Image) override;
    void setLockBackForMonitor(const QString &screenName, const QString &url, PersonalizationExport::WallpaperSetType type = PersonalizationExport::Type_Image) override;

private Q_SLOTS:
    void onMiniEffectChanged(bool value);

private:
    void onKWinConfigChanged(const QString &key);
    void onTitleHeightChanged();
    void onGlobalMenuChanged();
    void loadSupportedEffects();

private:
    Dtk::Core::DConfig *m_kwinTitleBarConfig = nullptr;
    Dtk::Core::DConfig *m_kwinAppMenuConfig = nullptr;
    Dtk::Core::DConfig *m_kwinCompositingConfig = nullptr;
};
