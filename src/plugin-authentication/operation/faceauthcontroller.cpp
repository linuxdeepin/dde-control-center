//SPDX-FileCopyrightText: 2025 - 2026 UnionTech Software Technology Co., Ltd.
//
//SPDX-License-Identifier: GPL-3.0-or-later

#include "faceauthcontroller.h"
#include "accountsuserdbusproxy.h"
#include <dareader/reader.h>
#include <unistd.h>
#include <QPainterPath>
#include <QBuffer>
#include <QPainter>
#include <DGuiApplicationHelper>
#include <DConfig>
#include <QDBusPendingCallWatcher>

#define FACEID_NUM    5
#define Faceimg_SIZE 210

DGUI_USE_NAMESPACE

namespace dccV25 {
namespace {

const QString faceAutoUnlockStatusKey = QStringLiteral("faceAutoUnlockStatus");
const QString domainUserFaceAutoUnlockEnableKey = QStringLiteral("domainUserFaceAutoUnlockEnable");

} // namespace

FaceAuthController::FaceAuthController(CharaMangerModel *model, CharaMangerWorker *worker, QObject *parent)
    : AbstractBiometricController(parent)
    , m_model(model)
    , m_worker(worker)
    , m_accountsConfig(Dtk::Core::DConfig::create("org.deepin.dde.control-center",
                                                 "org.deepin.dde.control-center.accounts", {}, this))
{
    // 设置主题类型
    DGuiApplicationHelper::ColorType type = DGuiApplicationHelper::instance()->themeType();
    if (type == DGuiApplicationHelper::LightType) {
        m_themeType = "light";
    } else if (type == DGuiApplicationHelper::DarkType) {
        m_themeType = "dark";
    }

    connect(DGuiApplicationHelper::instance(), &DGuiApplicationHelper::themeTypeChanged, this, [this](DGuiApplicationHelper::ColorType type) {
        if (type == DGuiApplicationHelper::LightType) {
            m_themeType = "light";
        } else if (type == DGuiApplicationHelper::DarkType) {
            m_themeType = "dark";
        }
    });

    // 连接信号
    connect(m_model, &CharaMangerModel::tryStartInputFace, this, &FaceAuthController::onTryStartInputFace);
    connect(m_model, &CharaMangerModel::enrollStatusTips, this, &FaceAuthController::onEnrollStatusTips);
    connect(m_model, &CharaMangerModel::enrollInfoState, this, &FaceAuthController::onEnrollInfoState);

    if (!m_accountsConfig || !m_accountsConfig->isValid())
        return;

    m_faceAutoUnlockStatus = m_accountsConfig->value(faceAutoUnlockStatusKey).toString();
    m_domainUserFaceAutoUnlockEnabled = m_accountsConfig->value(domainUserFaceAutoUnlockEnableKey).toBool();
    connect(m_accountsConfig, &Dtk::Core::DConfig::valueChanged, this, [this](const QString &key) {
        if (key == faceAutoUnlockStatusKey)
            m_faceAutoUnlockStatus = m_accountsConfig->value(key).toString();
        else if (key == domainUserFaceAutoUnlockEnableKey)
            m_domainUserFaceAutoUnlockEnabled = m_accountsConfig->value(key).toBool();
        else
            return;

        Q_EMIT faceAutoUnlockPolicyChanged();
    });

    const auto uid = getuid();
    m_accountsUser = new AccountsUserDBusProxy(uid, this);
    connect(m_accountsUser, &AccountsUserDBusProxy::GroupsChanged, this, [this, uid](const QVariant &value) {
        const bool wasSupported = faceAutoUnlockSupported();
        const auto names = value.toStringList();
        m_domainUser = value.userType() != QMetaType::QStringList || names.contains("domain")
            || (uid > 10000 && (names.contains("udcp") || names.contains("domain users")));

        if (wasSupported != faceAutoUnlockSupported())
            Q_EMIT faceAutoUnlockPolicyChanged();
    });

    connect(m_accountsUser, &AccountsUserDBusProxy::FaceAutoUnlockChanged, this, [this](const QVariant &value) {
        const bool wasSupported = faceAutoUnlockSupported();
        const bool wasEnabled = faceAutoUnlock();
        m_faceAutoUnlock = value.userType() == QMetaType::Bool ? std::optional<bool>{value.toBool()} : std::nullopt;

        if (wasSupported != faceAutoUnlockSupported())
            Q_EMIT faceAutoUnlockPolicyChanged();
        if (wasEnabled != faceAutoUnlock())
            Q_EMIT faceAutoUnlockChanged();
    });
}

void FaceAuthController::startEnroll()
{
    QString newName;
    for (int i = 0; i < FACEID_NUM; ++i) {
        newName = tr("Faceprint") + QString("%1").arg(i + 1);
        if (!m_model->facesList().contains(newName)) {
            break;
        }
    }
    setAddStage(CharaMangerModel::Processing);
    m_enrollFaceTips = "";
    emit enrollFaceTipsChanged();
    m_faceImgContent = "";
    emit faceImgContentChanged();
    m_enrollFaceInProgress = true;
    m_worker->entollStart(m_model->faceDriverName(), m_model->faceCharaType(), newName);
}

void FaceAuthController::stopEnroll()
{
    m_enrollFaceInProgress = false;
    m_worker->stopEnroll();
    setAddStage(CharaMangerModel::StartState);
}

void FaceAuthController::rename(const QString &oldName, const QString &newName)
{
    m_worker->renameCharaItem(m_model->faceCharaType(), oldName, newName);
    m_worker->refreshUserEnrollList(m_model->faceDriverName(), m_model->faceCharaType());
}

void FaceAuthController::remove(const QString &id)
{
    m_worker->deleteCharaItem(m_model->faceCharaType(), id);
}

bool FaceAuthController::isAvailable() const
{
    return m_model->faceDriverVaild();
}

QString FaceAuthController::getTypeName() const
{
    return tr("Face");
}

QString FaceAuthController::faceImgContent() const
{
    return m_faceImgContent;
}

bool FaceAuthController::enrollFaceSuccess() const
{
    return m_enrollFaceSuccess;
}

QString FaceAuthController::enrollFaceTips() const
{
    return m_enrollFaceTips;
}

bool FaceAuthController::faceAutoUnlockSupported() const
{
    return m_faceAutoUnlock.has_value() && m_accountsConfig && m_accountsConfig->isValid()
        && (!m_domainUser || m_domainUserFaceAutoUnlockEnabled);
}

bool FaceAuthController::faceAutoUnlockVisible() const
{
    return faceAutoUnlockSupported() && (m_faceAutoUnlockStatus == "Enabled" || m_faceAutoUnlockStatus == "Disabled");
}

bool FaceAuthController::faceAutoUnlockEnabled() const
{
    return faceAutoUnlockSupported() && m_faceAutoUnlockStatus == "Enabled";
}

bool FaceAuthController::faceAutoUnlock() const
{
    return m_faceAutoUnlock.value_or(false);
}

void FaceAuthController::setFaceAutoUnlock(bool enabled)
{
    if (!faceAutoUnlockEnabled() || m_model->facesList().isEmpty()) {
        Q_EMIT faceAutoUnlockChanged();
        return;
    }

    const QDBusPendingCall call = m_accountsUser->SetFaceAutoUnlock(enabled);
    auto *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, call, watcher] {
        if (call.isError()) {
            qWarning() << "Failed to set FaceAutoUnlock:" << call.error();
            Q_EMIT faceAutoUnlockChanged();
        }
        watcher->deleteLater();
    });
}

void FaceAuthController::onEnrollStatusTips(const QString &tips)
{
    m_enrollFaceTips = tips;
    emit enrollFaceTipsChanged();
}

void FaceAuthController::onEnrollInfoState(CharaMangerModel::AddInfoState state, const QString &tips)
{
    m_enrollFaceSuccess = state == CharaMangerModel::AddInfoState::Success;
    m_enrollFaceTips = m_enrollFaceSuccess ? tr("Use your face to unlock the device and make settings later") : tips;
    emit enrollFaceSuccessChanged();
    emit enrollFaceTipsChanged();
    emit enrollCompleted();
    stopEnroll();
    if (m_enrollFaceSuccess) {
        m_worker->refreshUserEnrollList(m_model->faceDriverName(), m_model->faceCharaType());
        setAddStage(CharaMangerModel::Success);
    } else {
        setAddStage(CharaMangerModel::Fail);
    }
}

void FaceAuthController::onTryStartInputFace(int fd)
{
    qDebug() << "add updateFaceImgContent to fd:" << fd;
    DA_read_frames(fd, this, updateFaceImgContent);
}

void FaceAuthController::updateFaceImgContent(void* const context, const DA_img *const img)
{
    if (!context)
        return;

    FaceAuthController *controller = static_cast<FaceAuthController *>(context);
    // Do not update after enroll completed.
    if (!controller->m_enrollFaceInProgress)
        return;

    QImage im((uchar *)img->data, img->width, img->height, QImage::Format_RGB888);

    QPixmap sourcePix = QPixmap::fromImage(im);
    int sourceSize = qMin(img->width, img->height);
    int offsetX = (img->width - sourceSize) / 2;
    int offsetY = (img->height - sourceSize) / 2;

    QPixmap croppedPix = sourcePix.copy(offsetX, offsetY, sourceSize, sourceSize)
                                   .scaled(Faceimg_SIZE, Faceimg_SIZE, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    
    // 创建圆形遮罩
    QPixmap pix(Faceimg_SIZE, Faceimg_SIZE);
    pix.fill(Qt::transparent);
    QPainter painter(&pix);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QPainterPath path;
    path.addEllipse(0, 0, Faceimg_SIZE, Faceimg_SIZE);
    painter.setClipPath(path);
    painter.drawPixmap(0, 0, croppedPix);

    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    pix.save(&buffer, "PNG");
    QString encode = buffer.data().toBase64();
    controller->m_faceImgContent = QString("%1,%2").arg("data:image/png;base64").arg(encode);
    buffer.close();
    emit controller->faceImgContentChanged();
}

} // namespace dccV25
