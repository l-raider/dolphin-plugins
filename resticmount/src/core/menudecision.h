// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "statefile.h"

#include <QString>

#include <functional>
#include <vector>

namespace resticmount
{

/// The context-menu entries for one folder (§3).
struct MenuDecision {
    /// "Mount restic repository" for this repository path (empty: not shown).
    QString mountRepository;
    /// "Open mounted repository" for this mount point (empty: not shown).
    QString openMountPoint;
    /// "Unmount restic repository" for this mount point (empty: not shown).
    QString unmountMountPoint;

    [[nodiscard]] bool isEmpty() const
    {
        return mountRepository.isEmpty() && openMountPoint.isEmpty() && unmountMountPoint.isEmpty();
    }
    friend bool operator==(const MenuDecision &, const MenuDecision &) = default;
};

/// What decideMenu() needs to know about the folder.
struct MenuInput {
    /// The folder's local path (as shown).
    QString path;
    /// Its canonical path (symlinks resolved); empty if it can't be resolved.
    QString canonicalPath;
    /// KIO reports it as slow (network or FUSE filesystem).
    bool isSlow = false;
    /// [ContextMenu] SkipSlowFilesystems.
    bool skipSlowFilesystems = false;
    /// Our mounts, already confirmed against the mount table (confirmedMounts()).
    std::vector<MountRecord> mounts;
};

/**
 * Which entries to show (§3):
 * - a folder at or below one of our mount points: "Unmount" only (never
 *   "Mount", even for a repository backed up inside a snapshot);
 * - a repository folder that is mounted: "Open mounted" + "Unmount";
 * - a repository folder that isn't: "Mount", unless it is on a slow
 *   filesystem and SkipSlowFilesystems is set (the setting only affects
 *   this repository check);
 * - anything else: nothing.
 * @p isRepo is only called when needed (it stats files).
 */
[[nodiscard]] MenuDecision decideMenu(const MenuInput &input, const std::function<bool(const QString &path)> &isRepo);

} // namespace resticmount
