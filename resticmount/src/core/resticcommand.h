// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

namespace resticmount
{

/// What to mount and how.
struct MountCommand {
    /// Canonical path of the repository directory.
    QString repository;
    QString mountPoint;
    /// Pass --insecure-no-password (repository without a password).
    bool noPassword = false;
    /// Pass --no-lock.
    bool noLock = false;
};

/**
 * The restic arguments for @p command:
 * `--repo=local:<repo> [--insecure-no-password] [--no-lock] mount -- <mount point>`.
 * The local: prefix stops a folder name like "sftp:x" from being read as
 * another backend; `--` stops a mount point starting with '-' from being read
 * as an option. Arguments go to QProcess as a list, never through a shell.
 */
[[nodiscard]] QStringList mountArguments(const MountCommand &command);

/// The variable kept from the RESTIC_* family.
inline constexpr auto keptResticVariable = "RESTIC_CACHE_DIR";

/**
 * @p base without any RESTIC_* variable except RESTIC_CACHE_DIR. Otherwise a
 * user's RESTIC_PASSWORD_COMMAND, RESTIC_PASSWORD_FILE, RESTIC_REPOSITORY or
 * RESTIC_HOST (which silently hides other hosts' snapshots) would override
 * what the daemon asks for.
 */
[[nodiscard]] QProcessEnvironment resticEnvironment(const QProcessEnvironment &base);

/// restic exit status, as documented in `restic help mount`.
enum class ResticExit {
    Success,
    /// Exit 1 (any error, e.g. damaged repository) or another unknown code.
    Failed,
    /// Exit 10: the repository does not exist.
    RepoMissing,
    /// Exit 11: the repository is already locked.
    Locked,
    /// Exit 12: the password is incorrect.
    WrongPassword,
    /// Killed by a signal / crashed.
    Crashed,
};

/// Maps a finished restic process to ResticExit.
[[nodiscard]] ResticExit classifyExit(int exitCode, bool crashed);

/**
 * Whether restic failed because it couldn't lock the repository, so
 * --no-lock would help: exit 11 (locked, e.g. a stale exclusive lock), or
 * exit 1 with "unable to create lock" (read-only repository: restic can't
 * write its lock file). Verified with restic 0.19.1, 2026-11-25.
 */
[[nodiscard]] bool isLockFailure(ResticExit exit, const QString &errorOutput);

} // namespace resticmount
