// SPDX-FileCopyrightText: 2024 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
#include "dccscreen.h"

#include "WayQtUtils.h"
#include "private/dccscreen_p.h"
#include "private/displaymodel.h"
#include "private/displayworker.h"

#include <QGuiApplication>

namespace dccV25 {

static double roundedRate(double rate)
{
    return qRound(rate * 100.0) / 100.0;
}

DccScreenItem *DccScreenItemPrivate::New(Monitor *monitor, DccScreen *screen)
{
    DccScreenItem *item = new DccScreenItem(screen);
    item->d_ptrDccScreenItem->m_monitor = monitor;
    QObject::connect(monitor, &Monitor::brightnessChanged, item, &DccScreenItem::brightnessChanged);
    QObject::connect(monitor, &Monitor::displayNameChanged, item, &DccScreenItem::displayNameChanged);
    return item;
}

DccScreenItemPrivate *DccScreenItemPrivate::Private(DccScreenItem *screenItem)
{
    return screenItem->d_ptrDccScreenItem.get();
}

DccScreenItemPrivate::DccScreenItemPrivate(DccScreenItem *screenItem)
    : q_ptr(screenItem)
{
}

DccScreenItemPrivate::~DccScreenItemPrivate() { }

bool DccScreenItem::canBrightness() const
{
    return d_ptrDccScreenItem->m_monitor->canBrightness();
}

double DccScreenItem::brightness() const
{
    return d_ptrDccScreenItem->m_monitor->brightness();
}

void DccScreenItem::setBrightness(const double brightness)
{
    if (this->brightness() == brightness) {
        return;
    }
    DccScreen *screen = static_cast<DccScreen *>(parent());
    DccScreenPrivate *ptr = DccScreenPrivate::Private(screen);
    ptr->worker()->setMonitorBrightness(d_ptrDccScreenItem->m_monitor, brightness);
}

QString DccScreenItem::name() const
{
    return d_ptrDccScreenItem->m_monitor->name();
}

QString DccScreenItem::displayName() const
{
    return d_ptrDccScreenItem->m_monitor->displayName();
}

DccScreenItem::DccScreenItem(QObject *parent)
    : QObject(parent)
    , d_ptrDccScreenItem(new DccScreenItemPrivate(this))
{
}

DccScreenItem::~DccScreenItem() { }

DccScreen *DccScreenPrivate::New(QList<Monitor *> monitors, DisplayWorker *worker, QObject *parent)
{
    DccScreen *screen = new DccScreen(parent);
    screen->d_ptrDccScreen->m_worker = worker;
    screen->d_ptrDccScreen->setMonitors(monitors);
    return screen;
}

DccScreenPrivate *DccScreenPrivate::Private(DccScreen *screen)
{
    return screen->d_ptrDccScreen.get();
}

DccScreenPrivate::DccScreenPrivate(DccScreen *screen)
    : q_ptr(screen)
    , m_screen(nullptr)
    , m_maxScale(1.0)
{
}

DccScreenPrivate::~DccScreenPrivate() { }

void DccScreenPrivate::setMonitors(QList<Monitor *> monitors)
{
    m_monitors = monitors;
    std::sort(m_monitors.begin(), m_monitors.end(), [](const Monitor *monitor1, const Monitor *monitor2) {
        return monitor1->name() < monitor2->name();
    });
    QStringList name;
    auto updateMaxScaleFun = [this]() {
        updateMaxScale();
    };
    for (auto monitor : m_monitors) {
        name << monitor->name();
        q_ptr->connect(monitor, &Monitor::currentModeChanged, q_ptr, updateMaxScaleFun);
        q_ptr->connect(monitor, &Monitor::enableChanged, q_ptr, updateMaxScaleFun);
        q_ptr->connect(monitor, &Monitor::displayNameChanged, q_ptr, &DccScreen::displayNameChanged);
        // A merged (clone) screen is represented by its primary monitor, but the
        // primary can change, so listen to every member instead of only the
        // current representative.
        q_ptr->connect(monitor, &Monitor::wallpaperChanged, q_ptr, &DccScreen::wallpaperChanged);
        m_screenItems.append(DccScreenItemPrivate::New(monitor, q_ptr));
    }
    Q_EMIT q_ptr->screenItemsChanged();
    m_name = name.join(" = ");
    updateResolutionList();
    updateRateList();
    updateScreen();
    updateMaxScale();
    q_ptr->connect(monitor(), &Monitor::modelListChanged, q_ptr, [this]() {
        updateResolutionList();
        updateRateList();
    });
    q_ptr->connect(monitor(), &Monitor::currentModeChanged, q_ptr, [this]() {
        updateResolutionList();
        updateRateList();
        q_ptr->currentResolutionChanged();
        q_ptr->currentRateChanged();
        q_ptr->availableFillModesChanged();
    });
    q_ptr->connect(monitor(), &Monitor::availableFillModesChanged, q_ptr, &DccScreen::availableFillModesChanged);
    q_ptr->connect(monitor(), &Monitor::currentFillModeChanged, q_ptr, &DccScreen::currentFillModeChanged);
    q_ptr->connect(monitor(), &Monitor::currentModeChanged, q_ptr, &DccScreen::currentModeChanged);
    q_ptr->connect(monitor(), &Monitor::enableChanged, q_ptr, &DccScreen::enableChanged);
    q_ptr->connect(monitor(), &Monitor::rotateChanged, q_ptr, &DccScreen::rotateChanged);
    q_ptr->connect(monitor(), &Monitor::rotateChanged, q_ptr, [this]() {
        if (WQt::Utils::isTreeland()) {
            Q_EMIT q_ptr->widthChanged();
            Q_EMIT q_ptr->heightChanged();
        }
    });
    q_ptr->connect(monitor(), &Monitor::scaleChanged, q_ptr, &DccScreen::scaleChanged);
    q_ptr->connect(monitor(), &Monitor::scaleChanged, q_ptr, &DccScreen::widthChanged);
    q_ptr->connect(monitor(), &Monitor::scaleChanged, q_ptr, &DccScreen::heightChanged);
    q_ptr->connect(monitor(), &Monitor::xChanged, q_ptr, &DccScreen::xChanged);
    q_ptr->connect(monitor(), &Monitor::yChanged, q_ptr, &DccScreen::yChanged);
    q_ptr->connect(monitor(), &Monitor::wChanged, q_ptr, &DccScreen::widthChanged);
    q_ptr->connect(monitor(), &Monitor::hChanged, q_ptr, &DccScreen::heightChanged);
    auto updateScreenFun = [this]() {
        updateScreen();
    };
    q_ptr->connect(qApp, &QGuiApplication::screenAdded, q_ptr, updateScreenFun);
    q_ptr->connect(qApp, &QGuiApplication::screenRemoved, q_ptr, updateScreenFun);
    // The representative monitor of a merged screen is the primary one, so a
    // primary change also changes the wallpaper this screen must report.
    if (m_monitors.size() > 1) {
        if (m_worker) {
            if (auto *model = m_worker->model()) {
                q_ptr->connect(model, &DisplayModel::primaryScreenChanged, q_ptr, &DccScreen::wallpaperChanged);
            }
        }
    }
}

Monitor *DccScreenPrivate::monitor()
{
    // A merged (clone) screen is made of several monitors, but the compositor
    // only renders the mirror output, which is the primary one. Use it as the
    // representative so the displayed wallpaper/resolution match the desktop.
    if (m_worker) {
        if (auto *model = m_worker->model()) {
            const QString primaryName = model->primary();
            if (!primaryName.isEmpty()) {
                for (int i = 0; i < m_monitors.size(); ++i) {
                    if (m_monitors.at(i)->name() == primaryName)
                        return m_monitors.at(i);
                }
            }
        }
    }

    return m_monitors.first();
}

QList<Monitor *> DccScreenPrivate::monitors()
{
    return m_monitors;
}

void DccScreenPrivate::setMode(QSize resolution, double rate)
{
    m_worker->backupConfig();
    for (auto monitor : m_monitors) {
        quint32 id = 0;
        for (auto mode : monitor->modeList()) {
            if (mode.width() == resolution.width() && mode.height() == resolution.height()) {
                if (roundedRate(mode.rate()) == roundedRate(rate)) {
                    id = mode.id();
                    break;
                } else if (id == 0) {
                    id = mode.id();
                }
            }
        }
        if (id != 0) {
            m_worker->setMonitorResolution(monitor, id);
        } else {
            m_worker->setMonitorResolutionBySize(monitor, resolution.width(), resolution.height());
        }
    }
    m_worker->applyChanges();
}

void DccScreenPrivate::setRotate(uint rotate)
{
    m_worker->backupConfig();
    for (auto monitor : m_monitors) {
        m_worker->setMonitorRotate(monitor, rotate);
    }
    m_worker->applyChanges();
}

void DccScreenPrivate::setFillMode(const QString &fileMode)
{
    m_worker->backupConfig();
    for (auto monitor : m_monitors) {
        m_worker->setCurrentFillMode(monitor, fileMode);
    }
}

void DccScreenPrivate::setScale(qreal scale)
{
    for (auto monitor : m_monitors) {
        m_worker->setIndividualScaling(monitor, scale);
    }
}

void DccScreenPrivate::updateResolutionList()
{
    QList<QSize> resolutionList;
    for (auto monitor = m_monitors.cbegin(); monitor != m_monitors.cend(); monitor++) {
        QList<QSize> tmpResolutionList;
        for (auto mode : (*monitor)->modeList()) {
            QSize tmpMode(mode.width(), mode.height());
            if (!tmpResolutionList.contains(tmpMode)) {
                tmpResolutionList.append(tmpMode);
            }
        }
        if (monitor == m_monitors.cbegin()) {
            resolutionList = tmpResolutionList;
        } else {
            for (auto it = resolutionList.begin(); it != resolutionList.end();) {
                if (tmpResolutionList.contains(*it)) {
                    it++;
                } else {
                    it = resolutionList.erase(it);
                }
            }
        }
    }
    if (m_resolutionList != resolutionList) {
        m_resolutionList = resolutionList;
        Q_EMIT q_ptr->resolutionListChanged();
    }
}

void DccScreenPrivate::updateRateList()
{
    QList<double> rateList;
    Resolution currentMode = monitor()->currentMode();
    for (auto mode : monitor()->modeList()) {
        if (mode.width() == currentMode.width() && mode.height() == currentMode.height()) {
            double rate = roundedRate(mode.rate());
            if (!rateList.contains(rate)) {
                rateList.append(rate);
            }
        }
    }
    if (m_rateList != rateList) {
        m_rateList = rateList;
        Q_EMIT q_ptr->rateListChanged();
    }
}

void DccScreenPrivate::updateScreen()
{
    QString name = monitor()->name();
    QRect rect = monitor()->rect();
    QScreen *tmpScreen = nullptr;
    for (auto screen : QGuiApplication::screens()) {
        if (rect == screen->geometry()) {
            if (name == screen->name()) {
                tmpScreen = screen;
            }
            if (!tmpScreen) {
                tmpScreen = screen;
            }
        }
    }
    if (tmpScreen != m_screen) {
        m_screen = tmpScreen;
        Q_EMIT q_ptr->screenChanged();
    }
}

void DccScreenPrivate::updateMaxScale()
{
    qreal maxScale = 3.0;
    for (auto monitor : m_monitors) {
        if (!monitor->enable()) {
            continue;
        }
        auto tmode = monitor->currentMode();
        if (tmode.width() == 0 || tmode.height() == 0) {
            maxScale = 1.0;
            break;
        }
        qreal maxWScale = tmode.width() / MinScreenWidth;
        qreal maxHScale = tmode.height() / MinScreenHeight;
        maxScale = std::min(maxScale, std::min(maxWScale, maxHScale));
    }
    if (maxScale < 1.0) {
        maxScale = 1.0;
    }
    if (m_maxScale != maxScale) {
        m_maxScale = maxScale;
        Q_EMIT q_ptr->maxScaleChanged();
    }
}

DccScreen::DccScreen(QObject *parent)
    : QObject(parent)
    , d_ptrDccScreen(new DccScreenPrivate(this))
{
}

DccScreen::~DccScreen() { }

QString DccScreen::name() const
{
    return d_ptrDccScreen->m_name;
}

QString DccScreen::displayName() const
{
    QStringList names;
    for (const Monitor *monitor : d_ptrDccScreen->m_monitors) {
        names << monitor->displayName();
    }
    return names.join(" = ");
}

bool DccScreen::enable() const
{
    return d_ptrDccScreen->monitor()->enable();
}

int DccScreen::x() const
{
    return d_ptrDccScreen->monitor()->x();
}

int DccScreen::y() const
{
    return d_ptrDccScreen->monitor()->y();
}

int DccScreen::width() const
{
    const auto *monitor = d_ptrDccScreen->monitor();
    if (!WQt::Utils::isTreeland()) {
        return monitor->scale() > 0 ? (monitor->w() / monitor->scale()) : monitor->w();
    }
    // Match wlroots wlr_output_effective_resolution: truncate (width / scale)
    // instead of rounding, so layout math agrees with wlr-randr.
    const bool rotated = monitor->rotate() == Monitor::Rotation90 || monitor->rotate() == Monitor::Rotation270;
    const int width = rotated ? monitor->h() : monitor->w();
    if (monitor->scale() <= 0) {
        return width;
    }
    return static_cast<int>(static_cast<float>(width) / static_cast<float>(monitor->scale()));
}

int DccScreen::height() const
{
    const auto *monitor = d_ptrDccScreen->monitor();
    if (!WQt::Utils::isTreeland()) {
        return monitor->scale() > 0 ? (monitor->h() / monitor->scale()) : monitor->h();
    }
    // Same wlroots truncation rule as width().
    const bool rotated = monitor->rotate() == Monitor::Rotation90 || monitor->rotate() == Monitor::Rotation270;
    const int height = rotated ? monitor->w() : monitor->h();
    if (monitor->scale() <= 0) {
        return height;
    }
    return static_cast<int>(static_cast<float>(height) / static_cast<float>(monitor->scale()));
}

QSize DccScreen::bestResolution() const
{
    Resolution resolution = d_ptrDccScreen->monitor()->bestMode();
    return QSize(resolution.width(), resolution.height());
}

QSize DccScreen::currentResolution() const
{
    auto mode = d_ptrDccScreen->monitor()->currentMode();
    return QSize(mode.width(), mode.height());
}

void DccScreen::setCurrentResolution(const QSize &resolution)
{
    d_ptrDccScreen->setMode(resolution, currentRate());
}

double DccScreen::bestRate() const
{
    return roundedRate(d_ptrDccScreen->monitor()->bestMode().rate());
}

double DccScreen::currentRate() const
{
    return roundedRate(d_ptrDccScreen->monitor()->currentMode().rate());
}

void DccScreen::setCurrentRate(const double &rate)
{
    d_ptrDccScreen->setMode(currentResolution(), rate);
}

QList<QSize> DccScreen::resolutionList() const
{
    return d_ptrDccScreen->m_resolutionList;
}

QList<double> DccScreen::rateList() const
{
    return d_ptrDccScreen->m_rateList;
}

uint DccScreen::rotate() const
{
    return d_ptrDccScreen->monitor()->rotate();
}

void DccScreen::setRotate(uint rotate)
{
    d_ptrDccScreen->setRotate(rotate);
}

double DccScreen::brightness() const
{
    return d_ptrDccScreen->monitor()->brightness();
}

QString DccScreen::currentFillMode() const
{
    QString fillMode = d_ptrDccScreen->monitor()->currentFillMode();
    return fillMode.isEmpty() ? "None" : fillMode;
}

void DccScreen::setCurrentFillMode(const QString &fill)
{
    d_ptrDccScreen->setFillMode(fill);
}

QStringList DccScreen::availableFillModes() const
{
    return currentResolution() == bestResolution() ? QStringList() : d_ptrDccScreen->monitor()->availableFillModes();
}

QScreen *DccScreen::screen() const
{
    return d_ptrDccScreen->m_screen;
}

qreal DccScreen::scale() const
{
    return d_ptrDccScreen->monitor()->scale();
}

void DccScreen::setScale(qreal scale)
{
    d_ptrDccScreen->setScale(scale);
}

qreal DccScreen::maxScale() const
{
    return d_ptrDccScreen->m_maxScale;
}

QList<DccScreenItem *> DccScreen::screenItems() const
{
    return d_ptrDccScreen->m_screenItems;
}

QString DccScreen::wallpaper() const
{
    return d_ptrDccScreen->monitor()->wallpaper();
}

} // namespace dccV25
