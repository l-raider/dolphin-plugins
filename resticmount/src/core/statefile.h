// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "mountinfo.h"

#include <QByteArray>
#include <QString>

#include <optional>
#include <vector>

namespace resticmount
{

/// Life cycle of one of our mounts.
enum class MountState {
    Mounting,
    Mounted,
    Unmounting,
};

/// One mount owned by the daemon, as written to the state file.
struct MountRecord {
    QString mountPoint;
    /// Canonical path of the repository directory.
    QString repository;
    MountState state = MountState::Mounting;
    /// "Keep mounted until I unmount": never idle-unmounted.
    bool pinned = false;

    friend bool operator==(const MountRecord &, const MountRecord &) = default;
};

/// Current state file format.
inline constexpr int stateFileVersion = 1;

/// The JSON text of the state file for @p records.
[[nodiscard]] QByteArray serializeState(const std::vector<MountRecord> &records);

/// Parses state file text; nullopt for malformed JSON, a different version
/// or an entry with missing/invalid fields.
[[nodiscard]] std::optional<std::vector<MountRecord>> parseState(const QByteArray &json);

/// Reads the state file; missing, unreadable or invalid gives no records.
[[nodiscard]] std::vector<MountRecord> readStateFile(const QString &path);

/**
 * Writes the state file atomically (QSaveFile), mode 0600, creating its
 * directory with mode 0700 if needed. Returns false on any failure.
 */
[[nodiscard]] bool writeStateFile(const QString &path, const std::vector<MountRecord> &records);

/// The records that are really mounted now: state Mounted or Unmounting, and
/// a FUSE mount at their mount point in @p table. A stale state file (after a
/// crash) yields nothing.
[[nodiscard]] std::vector<MountRecord> confirmedMounts(const std::vector<MountRecord> &records, const std::vector<MountEntry> &table);

} // namespace resticmount
