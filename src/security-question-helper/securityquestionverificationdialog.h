// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <DDialog>
#include <DLineEdit>

#include <QJsonArray>
#include <QDateTime>
#include <QMap>
#include <QPointer>

DWIDGET_USE_NAMESPACE

QT_BEGIN_NAMESPACE
class QLabel;
class QTimer;
QT_END_NAMESPACE

class SecurityQuestionVerificationDialog : public DDialog
{
    Q_OBJECT
public:
    explicit SecurityQuestionVerificationDialog(const QJsonArray &questionArray, bool isLock,
                                                const QString &unlockTimeStr = QString(),
                                                QWidget *parent = nullptr);

    QMap<int, QString> collectAnswers() const;
    void showError(const QString &errorMsg);
    void clearInputs();
    void updateRemainingAttempts(int remaining);
    void setLocked(const QString &unlockTimeStr);

Q_SIGNALS:
    void answersSubmitted();

private:
    void initUI();
    void onConfirmClicked();
    void updateStatusMessage(const QString &message, bool visible);
    void setInputsEnabled(bool enabled);
    void startCountdownTimer();
    void updateLockCountdown();

    QJsonArray m_questionArray;
    bool m_isLock;
    QMap<int, DLineEdit *> m_answerEdits;
    QLabel *m_statusLabel;
    QTimer *m_lockCountdownTimer;
    QAbstractButton *m_confirmButton;
    QPointer<QLineEdit> m_firstAnswerLineEdit;
    bool m_isLocked;
    QDateTime m_unlockTime;
};
