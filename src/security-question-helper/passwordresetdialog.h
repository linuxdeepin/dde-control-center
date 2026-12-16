// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "sq_helper_types.h"

#include <DDialog>
#include <DLineEdit>
#include <DPasswordEdit>

DWIDGET_USE_NAMESPACE

QT_BEGIN_NAMESPACE
class QFrame;
class QLabel;
QT_END_NAMESPACE

class PasswordResetDialog : public DDialog
{
    Q_OBJECT
public:
    explicit PasswordResetDialog(const ResetContext &ctx, QWidget *parent = nullptr);

    QString getPassword() const;
    QString getPasswordHint() const;

private:
    void initUI();
    bool validateInputs();
    void updateStrengthIndicator(int level);
    void showError(const QString &message);
    void clearAlert(DLineEdit *edit);
    void focusAndSelect(DLineEdit *edit);

    ResetContext m_ctx;
    DPasswordEdit *m_passwordEdit = nullptr;
    DPasswordEdit *m_repeatEdit = nullptr;
    DLineEdit *m_hintEdit = nullptr;
    QLabel *m_statusLabel = nullptr;
    QFrame *m_strengthBars[3] = { nullptr, nullptr, nullptr };
    QString m_capturedHint;
    int m_passwordLevel = 0;
};
