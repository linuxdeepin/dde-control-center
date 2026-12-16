// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "sq_helper_types.h"

#include <QWidget>

void refreshInputMethod(QWidget *widget);
InputMethodBackend detectInputMethodBackend();
QString runRemoteCommand(const InputMethodBackend &backend, const QStringList &arguments);
QString readRemoteState(const InputMethodBackend &backend);
void ensureInputMethodActivated(const InputMethodBackend &backend, QWidget *widget, const QString &stage);
void setupImeForWidget(const InputMethodBackend &backend, QWidget *widget);
