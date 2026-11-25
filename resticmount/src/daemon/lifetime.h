// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QTimer>

#include <chrono>

namespace resticmount
{

/**
 * Decides when the daemon quits: after it has been idle (nothing mounted,
 * nothing held, e.g. the settings dialog closed) for the grace period. The
 * grace period also covers startup, so the D-Bus call that started the
 * daemon arrives before it could quit.
 */
class Lifetime final : public QObject
{
    Q_OBJECT
public:
    static constexpr std::chrono::milliseconds defaultGrace{5000};

    explicit Lifetime(std::chrono::milliseconds grace = defaultGrace, QObject *parent = nullptr);

    /// Tells whether the manager is idle; starts or stops the countdown.
    void setIdle(bool idle);
    /// Keeps the daemon alive (e.g. while the settings dialog is open).
    void hold();
    void release();

Q_SIGNALS:
    void quitRequested();

private:
    void update();

    QTimer m_timer;
    bool m_idle = true;
    int m_holds = 0;
};

} // namespace resticmount
