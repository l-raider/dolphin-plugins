// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QString>

namespace resticmount
{

/// Name of our folder below $XDG_RUNTIME_DIR (default mount base and state file).
inline constexpr auto runtimeSubdir = "dolphin-restic-mount";

/// Longest folder-name part of a mount point, in UTF-16 code units.
inline constexpr qsizetype maxFolderNameLength = 64;

/// Hex characters of the path hash in a mount point name.
inline constexpr qsizetype pathHashLength = 12;

/// $XDG_RUNTIME_DIR/dolphin-restic-mount, or empty if @p runtimeDir is empty.
[[nodiscard]] QString runtimeDirectory(const QString &runtimeDir);

/// The state file: $XDG_RUNTIME_DIR/dolphin-restic-mount/mounts.json, or
/// empty if @p runtimeDir is empty. Always in the runtime directory, even
/// when the mount base directory is configured elsewhere, so the plugin can
/// always find it.
[[nodiscard]] QString stateFilePath(const QString &runtimeDir);

/**
 * A folder name made safe and readable: control characters and '/' become
 * '_', a leading '.' becomes '_' (no hidden folders), the result is cut to
 * maxFolderNameLength (never in the middle of a surrogate pair), and an empty
 * name becomes "repository".
 */
[[nodiscard]] QString sanitizeFolderName(const QString &name);

/// The first pathHashLength hex characters of sha256(@p canonicalRepoPath).
[[nodiscard]] QString pathHash(const QString &canonicalRepoPath);

/// <baseDir>/<sanitized repo folder name>-<pathHash>.
[[nodiscard]] QString mountPointFor(const QString &baseDir, const QString &canonicalRepoPath);

/// The wallet key: sha256 of the repository's `config` file bytes, in hex.
/// Copies of a repo share it, moving a repo doesn't change it.
[[nodiscard]] QString walletKey(const QByteArray &configBytes);

} // namespace resticmount
