// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ime_utils.h"

#include <QDebug>
#include <QGuiApplication>
#include <QInputMethod>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>

void refreshInputMethod(QWidget *widget)
{
    if (!widget) {
        return;
    }

    widget->setFocus(Qt::OtherFocusReason);
    if (QInputMethod *inputMethod = QGuiApplication::inputMethod()) {
        inputMethod->update(Qt::ImEnabled | Qt::ImHints | Qt::ImQueryInput);
        inputMethod->update(Qt::ImQueryAll);
        inputMethod->show();
    }
}

InputMethodBackend detectInputMethodBackend()
{
    auto buildBackend = [](const QString &name) {
        InputMethodBackend backend;
        backend.envName = name;
        if (name.isEmpty()) {
            return backend;
        }

        backend.executable = QStandardPaths::findExecutable(name);
        const QString remoteExecutable = QStandardPaths::findExecutable(QStringLiteral("%1-remote").arg(name));
        backend.remoteCommand = remoteExecutable.isEmpty() ? QStringLiteral("%1-remote").arg(name) : remoteExecutable;
        return backend;
    };

    const QString qtImModule = qEnvironmentVariable("QT_IM_MODULE");
    if (!qtImModule.isEmpty() && qtImModule != QStringLiteral("xim")) {
        InputMethodBackend backend = buildBackend(qtImModule);
        if (!backend.executable.isEmpty()) {
            return backend;
        }
    }

    for (const QString &candidate : { QStringLiteral("fcitx5"), QStringLiteral("fcitx") }) {
        InputMethodBackend backend = buildBackend(candidate);
        if (!backend.executable.isEmpty()) {
            return backend;
        }
    }

    return buildBackend(qtImModule);
}

QString runRemoteCommand(const InputMethodBackend &backend, const QStringList &arguments)
{
    if (backend.remoteCommand.isEmpty()) {
        return QString();
    }

    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(backend.remoteCommand, arguments);
    if (!process.waitForStarted(1000)) {
        return QString();
    }
    if (!process.waitForFinished(1500)) {
        process.kill();
        process.waitForFinished(500);
        return QStringLiteral("<timeout>");
    }
    if (process.exitStatus() != QProcess::NormalExit) {
        return QStringLiteral("<crash>");
    }

    return QString::fromLocal8Bit(process.readAllStandardOutput().trimmed());
}

QString readRemoteState(const InputMethodBackend &backend)
{
    return runRemoteCommand(backend, QStringList());
}

void ensureInputMethodActivated(const InputMethodBackend &backend,
                                QWidget *widget,
                                const QString &stage)
{
    if (!widget || !widget->hasFocus()) {
        return;
    }

    refreshInputMethod(widget);
    const QString stateBefore = readRemoteState(backend);
    if (stateBefore == QStringLiteral("0") || stateBefore == QStringLiteral("1")) {
        runRemoteCommand(backend, QStringList() << QStringLiteral("-o"));
        return;
    }

    qInfo() << "[SQ-Helper] IME state stage:" << stage << "state:" << stateBefore;
}

void setupImeForWidget(const InputMethodBackend &backend, QWidget *widget)
{
    if (!widget) {
        return;
    }

    QTimer::singleShot(0, widget, [widget] {
        refreshInputMethod(widget);
        QTimer::singleShot(50, widget, [widget] {
            refreshInputMethod(widget);
        });
    });

    for (const int delay : { 300, 800, 1500 }) {
        QTimer::singleShot(delay, widget, [backend, widget, delay] {
            ensureInputMethodActivated(backend, widget, QStringLiteral("delayed-%1ms").arg(delay));
        });
    }
}
