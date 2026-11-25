// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "idletracker.h"

#include <utility>

namespace resticmount
{

IdleTracker::IdleTracker(Clock clock)
    : m_clock(std::move(clock))
{
}

void IdleTracker::setTimeout(std::chrono::minutes timeout)
{
    m_timeout = timeout;
}

void IdleTracker::setWarnBeforeUnmount(bool warn)
{
    m_warn = warn;
}

void IdleTracker::add(const QString &mountPoint)
{
    m_entries.insert(mountPoint, Entry{.lastActive = m_clock(), .warned = false});
}

void IdleTracker::remove(const QString &mountPoint)
{
    m_entries.remove(mountPoint);
}

void IdleTracker::keepMounted(const QString &mountPoint)
{
    const auto it = m_entries.find(mountPoint);
    if (it != m_entries.end()) {
        *it = Entry{.lastActive = m_clock(), .warned = false};
    }
}

std::vector<IdleTracker::Decision> IdleTracker::check(const std::function<bool(const QString &)> &isBusy, const std::function<bool(const QString &)> &isPinned)
{
    using std::chrono::duration_cast;
    using std::chrono::seconds;

    std::vector<Decision> decisions;
    const auto now = m_clock();
    for (auto it = m_entries.begin(); it != m_entries.end(); ++it) {
        Entry &entry = it.value();
        if (m_timeout.count() == 0 || isPinned(it.key()) || isBusy(it.key())) {
            entry = Entry{.lastActive = now, .warned = false};
            continue;
        }
        const auto idle = now - entry.lastActive;
        if (idle >= m_timeout) {
            decisions.push_back(Decision{.mountPoint = it.key(), .action = Action::Unmount, .remaining = seconds{0}});
        } else if (m_warn && !entry.warned && idle >= m_timeout - idleWarningLead) {
            entry.warned = true;
            decisions.push_back(Decision{.mountPoint = it.key(), .action = Action::Warn, .remaining = duration_cast<seconds>(m_timeout - idle)});
        }
    }
    return decisions;
}

bool IdleTracker::isWarned(const QString &mountPoint) const
{
    const auto it = m_entries.constFind(mountPoint);
    return it != m_entries.cend() && it->warned;
}

std::optional<std::chrono::milliseconds> IdleTracker::timeUntilNextAction() const
{
    using std::chrono::duration_cast;
    using std::chrono::milliseconds;
    if (m_timeout.count() == 0) {
        return std::nullopt;
    }
    const auto now = m_clock();
    std::optional<milliseconds> next;
    for (const Entry &entry : m_entries) {
        auto due = entry.lastActive + m_timeout;
        if (m_warn && !entry.warned) {
            due -= idleWarningLead;
        }
        const milliseconds left = due > now ? duration_cast<milliseconds>(due - now) : milliseconds{0};
        if (!next || left < *next) {
            next = left;
        }
    }
    return next;
}

std::optional<std::chrono::seconds> IdleTracker::remaining(const QString &mountPoint) const
{
    const auto it = m_entries.constFind(mountPoint);
    if (it == m_entries.cend() || m_timeout.count() == 0) {
        return std::nullopt;
    }
    const auto idle = m_clock() - it->lastActive;
    if (idle >= m_timeout) {
        return std::chrono::seconds{0};
    }
    return std::chrono::duration_cast<std::chrono::seconds>(m_timeout - idle);
}

} // namespace resticmount
