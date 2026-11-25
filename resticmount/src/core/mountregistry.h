// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "statefile.h"

#include <QString>

#include <vector>

namespace resticmount
{

/**
 * The daemon's mounts and their states (Mounting → Mounted → Unmounting →
 * removed). A second mount request for a repository that is already present
 * in any state is refused, so two clicks or two Dolphin windows never start
 * two restic processes.
 */
class MountRegistry
{
public:
    enum class BeginResult {
        Started,
        AlreadyInProgress,
        AlreadyMounted,
    };

    /// Adds @p repository in state Mounting, unless it is already present.
    [[nodiscard]] BeginResult beginMount(const QString &repository, const QString &mountPoint);
    /// Mounting → Mounted. False if the repository isn't Mounting.
    bool markMounted(const QString &repository);
    /// Mounted → Unmounting. False if the mount point isn't Mounted.
    bool beginUnmount(const QString &mountPoint);
    /// Unmounting → Mounted (an unmount was cancelled). False otherwise.
    bool cancelUnmount(const QString &mountPoint);
    /// Removes the record for @p repository (any state). False if absent.
    bool remove(const QString &repository);
    /// Sets the pin of a mount. False if the mount point is unknown.
    bool setPinned(const QString &mountPoint, bool pinned);

    [[nodiscard]] const MountRecord *findByRepository(const QString &repository) const;
    [[nodiscard]] const MountRecord *findByMountPoint(const QString &mountPoint) const;
    [[nodiscard]] const std::vector<MountRecord> &records() const noexcept;
    [[nodiscard]] bool isEmpty() const noexcept;

private:
    [[nodiscard]] MountRecord *byMountPoint(const QString &mountPoint);

    std::vector<MountRecord> m_records;
};

} // namespace resticmount
