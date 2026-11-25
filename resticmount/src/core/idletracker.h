// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QHash>
#include <QString>

#include <chrono>
#include <functional>
#include <optional>
#include <vector>

namespace resticmount
{

/// How long before an idle unmount the warning is shown.
inline constexpr std::chrono::seconds idleWarningLead{60};

/**
 * Decides when idle mounts are warned about and unmounted (§5). A mount is
 * idle while no process uses it (see processesUsing()); pinned mounts are
 * never idle. The clock is injected so tests control time.
 */
class IdleTracker
{
public:
    using Clock = std::function<std::chrono::steady_clock::time_point()>;

    enum class Action {
        Warn,
        Unmount,
    };
    struct Decision {
        QString mountPoint;
        Action action = Action::Warn;
        /// Time left until the unmount (zero for Unmount).
        std::chrono::seconds remaining{0};
    };

    explicit IdleTracker(Clock clock = &std::chrono::steady_clock::now);

    /// Idle timeout; zero disables idle unmount.
    void setTimeout(std::chrono::minutes timeout);
    /// Whether a warning comes idleWarningLead before the unmount.
    void setWarnBeforeUnmount(bool warn);

    /// Starts tracking @p mountPoint as active now.
    void add(const QString &mountPoint);
    void remove(const QString &mountPoint);
    /// "Keep mounted": the mount counts as active now again.
    void keepMounted(const QString &mountPoint);

    /**
     * Checks every mount. @p isBusy tells whether processes use a mount,
     * @p isPinned whether it is pinned. Each mount is warned about at most
     * once per idle period.
     */
    [[nodiscard]] std::vector<Decision> check(const std::function<bool(const QString &)> &isBusy, const std::function<bool(const QString &)> &isPinned);

    /// Whether @p mountPoint was warned about in its current idle period
    /// (false again once it was in use, pinned or kept mounted).
    [[nodiscard]] bool isWarned(const QString &mountPoint) const;

    /// Time left until @p mountPoint is unmounted, if idle unmount applies.
    [[nodiscard]] std::optional<std::chrono::seconds> remaining(const QString &mountPoint) const;

    /**
     * Time until the next warning or unmount is due, if every mount stays
     * idle (zero when one is due now); nullopt when nothing is pending. The
     * daemon checks again then, rather than only every check interval: a
     * warning "unmounting in 60 s" must not be followed by a longer wait.
     */
    [[nodiscard]] std::optional<std::chrono::milliseconds> timeUntilNextAction() const;

private:
    struct Entry {
        std::chrono::steady_clock::time_point lastActive;
        bool warned = false;
    };

    Clock m_clock;
    std::chrono::minutes m_timeout{0};
    bool m_warn = true;
    QHash<QString, Entry> m_entries;
};

} // namespace resticmount
