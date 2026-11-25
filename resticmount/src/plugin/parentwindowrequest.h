// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "windowplatform.h"

#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QWindow>

#include <chrono>
#include <functional>

class QWidget;

namespace resticmount
{

/// What the daemon needs to place its dialogs on top of Dolphin (§2).
struct ParentWindowInfo {
    /// xdg-foreign handle (Wayland) or decimal window id (X11); may be empty.
    QString handle;
    /// xdg-activation token (Wayland); may be empty.
    QString activationToken;
};

/**
 * Collects ParentWindowInfo for the window of @p widget, then calls
 * @p done once and deletes itself. On Wayland, exporting the window and
 * getting an activation token are asynchronous; whatever arrived within
 * @p timeout is used. On X11 the window id is enough; elsewhere both are empty.
 */
class ParentWindowRequest final : public QObject
{
    Q_OBJECT
public:
    using Done = std::function<void(const ParentWindowInfo &)>;

    static constexpr std::chrono::milliseconds defaultTimeout{1500};
    /// The app id the activation token is requested for.
    static constexpr auto dolphinAppId = "org.kde.dolphin";

    static void start(QWidget *widget, Done done, std::chrono::milliseconds timeout = defaultTimeout);

private:
    ParentWindowRequest(QWindow *window, Done done, std::chrono::milliseconds timeout);
    void requestWayland();
    void maybeFinish();
    void finish();

    QPointer<QWindow> m_window;
    Done m_done;
    ParentWindowInfo m_info;
    bool m_haveHandle = false;
    bool m_haveToken = false;
    QTimer m_timeout;
};

} // namespace resticmount
