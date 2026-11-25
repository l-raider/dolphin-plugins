// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

namespace resticmount
{

/// Outcome of isResticRepo().
enum class RepoCheck {
    Repo,
    NotRepo,
    /// The directory's entries can't be looked up (EACCES/EPERM).
    NotSearchable,
    /// `config` looks real, but `keys/`, `snapshots/` or `data/` gave EACCES.
    RepoNotReadable,
};

/**
 * Whether @p dir is a local restic repository. Ported from kio-restic's
 * fileitemaction/repocheck.cpp. A directory is a repository when it contains:
 * - `config`: a regular file of 33 to 4096 bytes (content not checked);
 * - `keys/`: a directory with at least one regular file whose name is exactly
 *   64 lowercase hex characters;
 * - `snapshots/` and `data/`: directories.
 *
 * Only plain filesystem calls: nothing is opened except the `keys/` listing,
 * so it is cheap enough for building a context menu.
 */
[[nodiscard]] RepoCheck isResticRepo(const QString &dir);

} // namespace resticmount
