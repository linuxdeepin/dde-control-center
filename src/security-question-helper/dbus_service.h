// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "sq_helper_types.h"

#include <QPair>
#include <QString>

bool verifySecretQuestions(const ResetContext &ctx);
bool resetPasswordWithToken(const ResetContext &ctx, const QString &newPassword);
void setPasswordHint(const ResetContext &ctx, const QString &hint);
void invalidateSession(const ResetContext &ctx);

struct SqLimitsInfo {
    bool locked = false;
    int maxTries = 0;
    int numFailures = 0;
    QString unlockTime;
};

SqLimitsInfo querySqLimits(const QString &dbusObjectPath);
