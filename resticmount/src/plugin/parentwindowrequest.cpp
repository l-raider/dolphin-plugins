// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "parentwindowrequest.h"

#include <KWaylandExtras>
#include <kwindowsystem_version.h>

#include <QFutureWatcher>
#include <QGuiApplication>
#include <QWidget>

#include <utility>

namespace resticmount
{

void ParentWindowRequest::start(QWidget *widget, Done done, std::chrono::milliseconds timeout)
{
    QWindow *window = widget != nullptr ? widget->window()->windowHandle() : nullptr;
    const WindowPlatform platform = windowPlatformFor(QGuiApplication::platformName());
    if (window == nullptr || platform == WindowPlatform::Other) {
        done({});
        return;
    }
    if (platform == WindowPlatform::X11) {
        done(ParentWindowInfo{.handle = QString::number(window->winId()), .activationToken = {}});
        return;
    }
    auto *request = new ParentWindowRequest(window, std::move(done), timeout);
    request->requestWayland();
}

ParentWindowRequest::ParentWindowRequest(QWindow *window, Done done, std::chrono::milliseconds timeout)
    : m_window(window)
    , m_done(std::move(done))
{
    m_timeout.setSingleShot(true);
    connect(&m_timeout, &QTimer::timeout, this, &ParentWindowRequest::finish);
    m_timeout.start(timeout);
}

void ParentWindowRequest::requestWayland()
{
#if KWINDOWSYSTEM_VERSION >= QT_VERSION_CHECK(6, 28, 0)
    auto *exported = new QFutureWatcher<QString>(this);
    connect(exported, &QFutureWatcher<QString>::finished, this, [this, exported] {
        m_info.handle = exported->future().resultCount() > 0 ? exported->result() : QString();
        m_haveHandle = true;
        maybeFinish();
    });
    exported->setFuture(KWaylandExtras::exportToplevel(m_window));
#else
    // KF < 6.28: the signal-based API (deprecated since 6.28).
    connect(KWaylandExtras::self(), &KWaylandExtras::windowExported, this, [this](QWindow *window, const QString &handle) {
        if (window == m_window) {
            m_info.handle = handle;
            m_haveHandle = true;
            maybeFinish();
        }
    });
    KWaylandExtras::exportWindow(m_window);
#endif

#if KWINDOWSYSTEM_VERSION >= QT_VERSION_CHECK(6, 19, 0)
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher] {
        m_info.activationToken = watcher->future().resultCount() > 0 ? watcher->result() : QString();
        m_haveToken = true;
        maybeFinish();
    });
    watcher->setFuture(KWaylandExtras::xdgActivationToken(m_window, KWaylandExtras::lastInputSerial(m_window), QString::fromLatin1(dolphinAppId)));
#else
    // KF < 6.19: the signal-based API (deprecated since 6.19).
    const quint32 serial = KWaylandExtras::lastInputSerial(m_window);
    connect(KWaylandExtras::self(), &KWaylandExtras::xdgActivationTokenArrived, this, [this, serial](int tokenSerial, const QString &token) {
        if (static_cast<quint32>(tokenSerial) == serial) {
            m_info.activationToken = token;
            m_haveToken = true;
            maybeFinish();
        }
    });
    KWaylandExtras::requestXdgActivationToken(m_window, serial, QString::fromLatin1(dolphinAppId));
#endif
}

void ParentWindowRequest::maybeFinish()
{
    if (m_haveHandle && m_haveToken) {
        finish();
    }
}

void ParentWindowRequest::finish()
{
    if (m_done) {
        std::exchange(m_done, {})(m_info);
    }
    deleteLater();
}

} // namespace resticmount
