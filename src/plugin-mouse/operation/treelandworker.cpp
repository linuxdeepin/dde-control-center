// SPDX-FileCopyrightText: 2025 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "treelandworker.h"

using namespace DCC_MOUSE;

TreeLandWorker::TreeLandWorker(QObject *parent)
    : QObject(parent)
{
}

void TreeLandWorker::active()
{
#ifdef Enable_Treeland
    if (m_appearanceManager.isNull()) {
        m_appearanceManager.reset(new TreelandAppearanceManager(this));
        connect(m_appearanceManager.get(),
                &TreelandAppearanceManager::activeChanged,
                this,
                [this]() {
                    if (m_appearanceManager->isActive()) {
                    } else {
                        // clear();
                    }
                });
    }
#endif
}

void TreeLandWorker::setCursorSize(int size)
{
#ifdef Enable_Treeland
    if (m_appearanceManager) {
        m_appearanceManager->set_cursor_size(size, size);
    }
#endif
}

#ifdef Enable_Treeland
TreelandAppearanceManager::TreelandAppearanceManager(QObject *parent)
    : QWaylandClientExtensionTemplate<TreelandAppearanceManager>(1)
{
    setParent(parent);
}

TreelandAppearanceManager::~TreelandAppearanceManager()
{
    if (isInitialized())
        QtWayland::treeland_appearance_manager_v1::destroy();
}
#endif
