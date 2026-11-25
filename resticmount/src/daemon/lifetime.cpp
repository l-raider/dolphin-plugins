// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lifetime.h"

namespace resticmount
{

Lifetime::Lifetime(std::chrono::milliseconds grace, QObject *parent)
    : QObject(parent)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(grace);
    connect(&m_timer, &QTimer::timeout, this, &Lifetime::quitRequested);
    update();
}

void Lifetime::setIdle(bool idle)
{
    m_idle = idle;
    update();
}

void Lifetime::hold()
{
    ++m_holds;
    update();
}

void Lifetime::release()
{
    if (m_holds > 0) {
        --m_holds;
    }
    update();
}

void Lifetime::update()
{
    if (m_idle && m_holds == 0) {
        m_timer.start();
    } else {
        m_timer.stop();
    }
}

} // namespace resticmount
