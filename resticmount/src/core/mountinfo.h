// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QString>
#include <QtGlobal>

#include <optional>
#include <vector>

namespace resticmount
{

/// One line of /proc/<pid>/mountinfo (only the fields we use).
struct MountEntry {
    QString mountPoint;
    /// Filesystem type, e.g. "fuse" or "fuse.sshfs".
    QString fsType;
    /// Mount source, e.g. "restic:8432716274" for a restic mount.
    QString source;
    /// The filesystem's device in the kernel's internal encoding
    /// ((major << 20) | minor), as /proc/<pid>/fdinfo shows it ("sdev:").
    quint64 device = 0;
};

/// The kernel's internal device number for "major:minor" (0 if malformed).
[[nodiscard]] quint64 kernelDevice(const QByteArray &majorMinor);

/// The default location of the mount table.
inline constexpr auto procSelfMountInfo = "/proc/self/mountinfo";

/**
 * Parses mountinfo text (see proc(5)). Octal escapes (\040 for space, \011,
 * \012, \134) in the mount point and source are decoded; malformed lines are
 * skipped.
 */
[[nodiscard]] std::vector<MountEntry> parseMountInfo(const QByteArray &text);

/// Reads and parses @p path; an unreadable file gives an empty table.
[[nodiscard]] std::vector<MountEntry> readMountInfo(const QString &path = QString::fromLatin1(procSelfMountInfo));

/// The entry mounted exactly at @p mountPoint (the last one, if stacked).
[[nodiscard]] std::optional<MountEntry> findMount(const std::vector<MountEntry> &table, const QString &mountPoint);

/// Whether @p entry is a FUSE mount (fstype "fuse" or "fuse.<subtype>").
[[nodiscard]] bool isFuse(const MountEntry &entry);

/// Whether @p path is @p dir itself or below it (both absolute, clean paths).
[[nodiscard]] bool isSameOrBelow(const QString &path, const QString &dir);

} // namespace resticmount
