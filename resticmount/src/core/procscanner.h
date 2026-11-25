// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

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
 * Result sorted by pid.
 */
[[nodiscard]] std::vector<ProcessUse> processesUsing(const QString &dir, std::span<const pid_t> ignore = {}, const QString &procRoot = QStringLiteral("/proc"));

} // namespace resticmount
