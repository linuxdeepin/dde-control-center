// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "securityquestionverificationdialog.h"
#include "sq_helper_types.h"
#include "ime_utils.h"

#include <DPaletteHelper>
#include <DPlatformWindowHandle>
#include <DFontSizeManager>

#include <QGuiApplication>
#include <QAbstractButton>
#include <QApplication>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLayout>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>

class AnswerInputFilter : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *obj, QEvent *event) override
    {
        if (event->type() == QEvent::KeyPress) {
            auto *keyEvent = static_cast<QKeyEvent *>(event);
            if (keyEvent->key() == Qt::Key_Space)
                return true;
        }
        return QObject::eventFilter(obj, event);
    }
};

SecurityQuestionVerificationDialog::SecurityQuestionVerificationDialog(const QJsonArray &questionArray, bool isLock,
                                                                       const QString &unlockTimeStr, QWidget *parent)
    : DDialog(parent)
    , m_questionArray(questionArray)
    , m_isLock(isLock)
    , m_statusLabel(nullptr)
    , m_lockCountdownTimer(nullptr)
    , m_confirmButton(nullptr)
    , m_isLocked(false)
{
    if (!unlockTimeStr.isEmpty()) {
        m_unlockTime = QDateTime::fromString(unlockTimeStr, Qt::ISODate);
        m_isLocked = m_unlockTime.isValid() && m_unlockTime > QDateTime::currentDateTime();
    }
    initUI();
}

void SecurityQuestionVerificationDialog::initUI()
{
    setAttribute(Qt::WA_ShowWithoutActivating, false);
    setAttribute(Qt::WA_InputMethodEnabled, true);
    setFocusPolicy(Qt::StrongFocus);

    // 锁屏/登录界面本身是置顶全屏窗口，X11 下通过 X11BypassWindowManagerHint 保持顶层。
    // 注意：不要同时设置 Qt::WindowStaysOnTopHint，在 greeter 的 DXCB/X11 环境下
    // 会导致内容子窗口不创建，整个对话框显示为灰色空白；Wayland 下使用 onScreenDisplay。
    const bool isWayland = QGuiApplication::platformName().contains(QStringLiteral("wayland"), Qt::CaseInsensitive);
    Qt::WindowFlags flags = windowFlags();
    if (isWayland) {
        flags |= Qt::WindowStaysOnTopHint;
    } else {
        flags |= Qt::X11BypassWindowManagerHint;
    }
    setWindowFlags(flags);

    winId();
    if (QWindow *window = windowHandle()) {
        if (QGuiApplication::platformName().contains(QStringLiteral("wayland"), Qt::CaseInsensitive)) {
            window->setProperty("_d_dwayland_window-type", "onScreenDisplay");
        }
    }

    auto *platformHandle = new DPlatformWindowHandle(this, this);
    platformHandle->setWindowRadius(12);
    // 禁用 DXCB 默认半透明边框，避免 greeter 深色皮肤下出现白色描边
    platformHandle->setBorderWidth(0);

    setWindowIcon(QIcon::fromTheme(QStringLiteral("dialog-warning")));
    setIcon(QIcon::fromTheme(QStringLiteral("dialog-warning")));
    // DDialog 的标题栏标题通过 DTitlebar 同步到父窗口的 windowTitle；
    // 直接调用 QWidget::setWindowTitle 会触发 DTK 的信号递归，导致栈溢出。
    setTitle(QString());
    setModal(true);
    setWindowModality(Qt::ApplicationModal);
    setOnButtonClickedClose(false);
    setCloseButtonVisible(true);
    setSpacing(0);
    setContentLayoutContentsMargins(QMargins(10, 0, 10, 0));
    setFixedWidth(460);

    QWidget *contentWidget = new QWidget(this);
    contentWidget->setAttribute(Qt::WA_InputMethodEnabled, true);
    contentWidget->setFocusPolicy(Qt::StrongFocus);
    QVBoxLayout *mainLayout = new QVBoxLayout(contentWidget);
    mainLayout->setSpacing(0);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setAlignment(Qt::AlignTop);

    QLabel *titleLabel = new QLabel(tr("Reset Password"), contentWidget);
    titleLabel->setAlignment(Qt::AlignCenter);
    DFontSizeManager::instance()->bind(titleLabel, DFontSizeManager::T5, QFont::DemiBold);
    mainLayout->addWidget(titleLabel);
    mainLayout->addSpacing(2);

    QLabel *subtitleLabel = new QLabel(
        tr("Please answer the following security questions to reset your password"), contentWidget);
    subtitleLabel->setAlignment(Qt::AlignCenter);
    subtitleLabel->setWordWrap(true);
    DFontSizeManager::instance()->bind(subtitleLabel, DFontSizeManager::T8);
    mainLayout->addWidget(subtitleLabel);
    mainLayout->addSpacing(16);

    const QFont labelFont = DFontSizeManager::instance()->get(DFontSizeManager::T7);
    const QFontMetrics labelFontMetrics(labelFont);
    const int labelWidth = qMax(labelFontMetrics.horizontalAdvance(tr("question%1").arg(1)),
                                labelFontMetrics.horizontalAdvance(tr("answer%1").arg(1)));

    int questionNumber = 1;
    for (const QJsonValue &value : m_questionArray) {
        const int index = value.toInt();
        const QString text = questionText(index);
        if (text.isEmpty()) {
            continue;
        }

        if (questionNumber > 1) {
            mainLayout->addSpacing(16);
        }

        QHBoxLayout *questionRow = new QHBoxLayout;
        questionRow->setContentsMargins(0, 0, 0, 0);
        questionRow->setSpacing(10);

        QLabel *questionLabel = new QLabel(tr("question%1").arg(questionNumber), contentWidget);
        DFontSizeManager::instance()->bind(questionLabel, DFontSizeManager::T7);
        questionLabel->setFixedWidth(labelWidth);
        questionRow->addWidget(questionLabel, 0, Qt::AlignVCenter);

        DLineEdit *questionEdit = new DLineEdit(contentWidget);
        questionEdit->setFixedHeight(30);
        questionEdit->setText(text);
        questionEdit->setPlaceholderText(QString());
        questionEdit->lineEdit()->setReadOnly(true);
        questionEdit->lineEdit()->setContextMenuPolicy(Qt::NoContextMenu);
        questionEdit->setFocusPolicy(Qt::NoFocus);
        questionEdit->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        questionEdit->setClearButtonEnabled(false);
        DFontSizeManager::instance()->bind(questionEdit, DFontSizeManager::T7);
        questionRow->addWidget(questionEdit, 1);
        mainLayout->addLayout(questionRow);
        mainLayout->addSpacing(8);

        QHBoxLayout *answerRow = new QHBoxLayout;
        answerRow->setContentsMargins(0, 0, 0, 0);
        answerRow->setSpacing(10);

        QLabel *answerLabel = new QLabel(tr("answer%1").arg(questionNumber), contentWidget);
        DFontSizeManager::instance()->bind(answerLabel, DFontSizeManager::T7);
        answerLabel->setFixedWidth(labelWidth);
        answerRow->addWidget(answerLabel, 0, Qt::AlignVCenter);

        auto *answerEdit = new DLineEdit(contentWidget);
        answerEdit->setFixedHeight(30);
        answerEdit->setPlaceholderText(tr("Required"));
        answerEdit->setClearButtonEnabled(true);
        answerEdit->lineEdit()->installEventFilter(new AnswerInputFilter(answerEdit));
        answerEdit->lineEdit()->setContextMenuPolicy(Qt::NoContextMenu);
        DFontSizeManager::instance()->bind(answerEdit, DFontSizeManager::T7);
        answerRow->addWidget(answerEdit, 1);
        mainLayout->addLayout(answerRow);

        m_answerEdits.insert(index, answerEdit);
        if (!m_firstAnswerLineEdit) {
            m_firstAnswerLineEdit = answerEdit->lineEdit();
        }
        ++questionNumber;
    }

    QWidget *statusArea = new QWidget(contentWidget);
    statusArea->setMinimumHeight(57);
    QVBoxLayout *statusLayout = new QVBoxLayout(statusArea);
    statusLayout->setContentsMargins(0, 0, 0, 0);
    statusLayout->setSpacing(0);
    statusLayout->addSpacerItem(new QSpacerItem(1, 0, QSizePolicy::Minimum, QSizePolicy::Expanding));

    m_statusLabel = new QLabel(statusArea);
    QFont statusFont = m_statusLabel->font();
    statusFont.setPixelSize(12);
    m_statusLabel->setFont(statusFont);
    m_statusLabel->setAlignment(Qt::AlignCenter);
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setVisible(false);
    DPalette pa = DPaletteHelper::instance()->palette(m_statusLabel);
    pa.setColor(DPalette::WindowText, pa.color(DPalette::TextWarning));
    DPaletteHelper::instance()->setPalette(m_statusLabel, pa);
    statusLayout->addWidget(m_statusLabel);
    mainLayout->addWidget(statusArea);

    addContent(contentWidget);

    if (m_firstAnswerLineEdit) {
        setFocusProxy(m_firstAnswerLineEdit);
        contentWidget->setFocusProxy(m_firstAnswerLineEdit);
    }

    const int cancelButtonIndex = addButton(tr("Cancel"));
    const int confirmButtonIndex = addButton(tr("Confirm"), true, DDialog::ButtonRecommend);

    if (confirmButtonIndex >= 0 && confirmButtonIndex < buttonCount()) {
        m_confirmButton = getButton(confirmButtonIndex);
    }

    // 将 DDialog 内容区与按钮区之间的 10px 间距调整为 8px
    if (QLayout *dialogLayout = layout()) {
        for (int i = 0; i < dialogLayout->count(); ++i) {
            QLayoutItem *item = dialogLayout->itemAt(i);
            if (item && item->spacerItem() && item->spacerItem()->sizeHint().height() == 10) {
                item->spacerItem()->changeSize(1, 8, QSizePolicy::Minimum, QSizePolicy::Fixed);
                break;
            }
        }
        dialogLayout->invalidate();
    }

    QObject::connect(this, &DDialog::buttonClicked, this,
                     [this, cancelButtonIndex, confirmButtonIndex](int index, const QString &) {
        if (index == cancelButtonIndex) {
            reject();
            return;
        }
        if (index == confirmButtonIndex) {
            onConfirmClicked();
            return;
        }
        reject();
    });

    if (m_firstAnswerLineEdit) {
        QObject::connect(qApp, &QApplication::focusChanged, this,
                         [first = m_firstAnswerLineEdit](QWidget *, QWidget *now) {
            if (now == first) {
                InputMethodBackend backend = detectInputMethodBackend();
                ensureInputMethodActivated(backend, first, QStringLiteral("focus-changed"));
            }
        });
    }

    QTimer::singleShot(0, this, [this] {
        if (m_firstAnswerLineEdit) {
            show();
            raise();
            activateWindow();
            if (QWindow *window = windowHandle()) {
                window->raise();
                window->requestActivate();
            }
            // X11 下主动 grab 鼠标和键盘，Wayland 下跨进程 grab 受 compositor 限制
            if (!QGuiApplication::platformName().contains(QStringLiteral("wayland"), Qt::CaseInsensitive)) {
                if (QWindow *w = windowHandle()) {
                    w->setMouseGrabEnabled(true);
                    w->setKeyboardGrabEnabled(true);
                }
            }

            if (!m_isLocked) {
                m_firstAnswerLineEdit->setFocus(Qt::OtherFocusReason);
                refreshInputMethod(m_firstAnswerLineEdit);

                QTimer::singleShot(50, this, [first = m_firstAnswerLineEdit] {
                    refreshInputMethod(first);
                });
            }
        }
    });

    InputMethodBackend backend = detectInputMethodBackend();
    for (const int delay : { 300, 800, 1500 }) {
        QTimer::singleShot(delay, this, [this, delay, backend, first = m_firstAnswerLineEdit] {
            if (first && !m_isLocked) {
                ensureInputMethodActivated(backend, first, QStringLiteral("delayed-%1ms").arg(delay));
            }
        });
    }

    if (m_isLocked) {
        setInputsEnabled(false);
        startCountdownTimer();
    }
}

void SecurityQuestionVerificationDialog::onConfirmClicked()
{
    bool hasEmpty = false;
    QWidget *firstEmptyWidget = nullptr;

    for (auto it = m_answerEdits.constBegin(); it != m_answerEdits.constEnd(); ++it) {
        it.value()->hideAlertMessage();
        it.value()->lineEdit()->setProperty("_d_dtk_lineedit_opacity", true);
        it.value()->setAlert(false);
        if (it.value()->text().trimmed().isEmpty()) {
            it.value()->lineEdit()->setProperty("_d_dtk_lineedit_opacity", false);
            it.value()->setAlert(true);
            it.value()->showAlertMessage(tr("Content cannot be empty"), it.value(), 2000);
            hasEmpty = true;
            if (!firstEmptyWidget) {
                firstEmptyWidget = it.value();
            }
        }
    }

    if (firstEmptyWidget) {
        firstEmptyWidget->setFocus(Qt::OtherFocusReason);
    }

    if (!hasEmpty) {
        Q_EMIT answersSubmitted();
    }
}

QMap<int, QString> SecurityQuestionVerificationDialog::collectAnswers() const
{
    QMap<int, QString> answers;
    for (auto it = m_answerEdits.constBegin(); it != m_answerEdits.constEnd(); ++it) {
        answers.insert(it.key(), it.value()->text().trimmed());
    }
    return answers;
}

void SecurityQuestionVerificationDialog::showError(const QString &errorMsg)
{
    updateStatusMessage(errorMsg, !errorMsg.isEmpty());
}

void SecurityQuestionVerificationDialog::clearInputs()
{
    for (auto it = m_answerEdits.constBegin(); it != m_answerEdits.constEnd(); ++it) {
        it.value()->clear();
        it.value()->hideAlertMessage();
        it.value()->lineEdit()->setProperty("_d_dtk_lineedit_opacity", true);
        it.value()->setAlert(false);
    }
}

void SecurityQuestionVerificationDialog::updateRemainingAttempts(int remaining)
{
    if (remaining > 0) {
        updateStatusMessage(tr("Remaining attempts: %1").arg(remaining), true);
    } else {
        updateStatusMessage(QString(), false);
    }
}

void SecurityQuestionVerificationDialog::updateStatusMessage(const QString &message, bool visible)
{
    const bool showMessage = visible && !message.isEmpty();
    if (showMessage) {
        m_statusLabel->setText(message);
        const int textWidth = qMax(1, width() - 20);
        m_statusLabel->setFixedHeight(m_statusLabel->heightForWidth(textWidth));
        m_statusLabel->setVisible(true);
    } else {
        m_statusLabel->setVisible(false);
        m_statusLabel->clear();
    }

    QTimer::singleShot(0, this, [this] {
        QWidget *statusArea = m_statusLabel->parentWidget();
        if (statusArea) {
            if (QLayout *statusLayout = statusArea->layout()) {
                statusLayout->invalidate();
                statusLayout->activate();
            }
            statusArea->updateGeometry();
            if (QWidget *content = statusArea->parentWidget()) {
                if (QLayout *contentLayout = content->layout()) {
                    contentLayout->invalidate();
                    contentLayout->activate();
                }
                content->updateGeometry();
            }
        }
        if (QLayout *dialogLayout = layout()) {
            dialogLayout->invalidate();
            dialogLayout->activate();
        }
        setMinimumHeight(0);
        resize(width(), sizeHint().height());
    });
}

void SecurityQuestionVerificationDialog::setLocked(const QString &unlockTimeStr)
{
    if (!unlockTimeStr.isEmpty()) {
        m_unlockTime = QDateTime::fromString(unlockTimeStr, Qt::ISODate);
    }
    if (!m_unlockTime.isValid())
        return;
    m_isLocked = true;
    setInputsEnabled(false);
    startCountdownTimer();
}

void SecurityQuestionVerificationDialog::setInputsEnabled(bool enabled)
{
    for (auto it = m_answerEdits.constBegin(); it != m_answerEdits.constEnd(); ++it) {
        it.value()->setEnabled(enabled);
        it.value()->lineEdit()->setReadOnly(!enabled);
        it.value()->lineEdit()->setFocusPolicy(enabled ? Qt::StrongFocus : Qt::NoFocus);
    }
    if (m_confirmButton) {
        m_confirmButton->setEnabled(enabled);
    }
}

void SecurityQuestionVerificationDialog::startCountdownTimer()
{
    updateLockCountdown();
    if (!m_lockCountdownTimer) {
        m_lockCountdownTimer = new QTimer(this);
        m_lockCountdownTimer->setInterval(30 * 1000);
        QObject::connect(m_lockCountdownTimer, &QTimer::timeout,
                         this, &SecurityQuestionVerificationDialog::updateLockCountdown);
    }
    m_lockCountdownTimer->start();
}

void SecurityQuestionVerificationDialog::updateLockCountdown()
{
    qint64 remainingSecs = QDateTime::currentDateTime().secsTo(m_unlockTime);
    if (remainingSecs <= 0) {
        m_isLocked = false;
        updateStatusMessage(QString(), false);
        if (m_lockCountdownTimer) {
            m_lockCountdownTimer->stop();
        }
        setInputsEnabled(true);
        if (m_firstAnswerLineEdit) {
            m_firstAnswerLineEdit->setFocus(Qt::OtherFocusReason);
        }
        return;
    }

    int remainingMinutes = static_cast<int>((remainingSecs + 59) / 60);
    updateStatusMessage(
        tr("Too many failed attempts. Please try again in %n minutes.", nullptr, remainingMinutes), true);
}
