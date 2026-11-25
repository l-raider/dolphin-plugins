// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

#include <optional>
#include <span>
#include <vector>

#include <sys/types.h>

namespace resticmount
{

/// A process that uses something inside a mount.
struct ProcessUse {
    pid_t pid = 0;
    /// Short command name (/proc/<pid>/comm).
    QString name;

    friend bool operator==(const ProcessUse &, const ProcessUse &) = default;
};

/**
 * Finds the processes using @p dir or anything below it, like `fuser -m`:
 * the current directory, root directory, open file descriptors and mapped
 * files of every process listed in @p procRoot (normally "/proc") are
 * checked. Processes in @p ignore (e.g. restic itself) and entries we can't
 * read are skipped. Our mounts are made without --allow-other, so only the
 * user's own processes can use them, and those are all readable: the scan is
 * complete for our purpose.
 *
 * With @p watchedDevice, a process also counts when it has an inotify watch
 * on that filesystem (/proc/<pid>/fdinfo "sdev:", see MountEntry::device):
 * that is how a file manager showing a folder of the mount looks, at any
 * depth (Dolphin holds no open file there, verified 2026-11-25). Watches
 * don't keep a mount busy for unmounting, so leave it out for that check.
 *
 * Result sorted by pid.
 */
[[nodiscard]] std::vector<ProcessUse> processesUsing(const QString &dir,
                                                     std::span<const pid_t> ignore = {},
                                                     const QString &procRoot = QStringLiteral("/proc"),
                                                     std::optional<quint64> watchedDevice = std::nullopt);

} // namespace resticmount
