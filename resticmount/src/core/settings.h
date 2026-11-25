// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>
#include <QStringList>

#include <chrono>
#include <expected>

namespace resticmount
{

/// Default values; the .kcfg file uses the same (checked by a test).
namespace defaults
{
inline constexpr bool openAfterMount = true;
inline constexpr bool noLock = false;
inline constexpr int idleTimeoutMinutes = 30;
inline constexpr int checkIntervalSeconds = 60;
inline constexpr bool warnBeforeUnmount = true;
inline constexpr bool showTrayIcon = true;
inline constexpr bool skipSlowFilesystems = false;
} // namespace defaults

/// Longest TimeoutMinutes: one week (also the settings dialog's maximum).
/// Larger values would overflow steady_clock arithmetic.
inline constexpr int maxIdleTimeoutMinutes = 7 * 24 * 60;

/// Allowed range of CheckIntervalSeconds.
inline constexpr int minCheckIntervalSeconds = 5;
inline constexpr int maxCheckIntervalSeconds = 3600;

/// The values as found in the config file, before validation.
struct RawSettings {
    QString baseDirectory;
    bool openAfterMount = defaults::openAfterMount;
    QString resticExecutable;
    bool noLock = defaults::noLock;
    int idleTimeoutMinutes = defaults::idleTimeoutMinutes;
    int checkIntervalSeconds = defaults::checkIntervalSeconds;
    bool warnBeforeUnmount = defaults::warnBeforeUnmount;
    bool showTrayIcon = defaults::showTrayIcon;
    bool skipSlowFilesystems = defaults::skipSlowFilesystems;
};

/// Validated settings, ready to use.
struct Settings {
    /// Absolute; the default resolved. Empty if it can't be determined
    /// (no $XDG_RUNTIME_DIR and nothing configured): mounting then refuses.
    QString baseDirectory;
    bool openAfterMount = defaults::openAfterMount;
    /// As configured (empty = look up in PATH); checked at mount time.
    QString resticExecutable;
    bool noLock = defaults::noLock;
    /// Zero = never.
    std::chrono::minutes idleTimeout{defaults::idleTimeoutMinutes};
    std::chrono::seconds checkInterval{defaults::checkIntervalSeconds};
    bool warnBeforeUnmount = defaults::warnBeforeUnmount;
    bool showTrayIcon = defaults::showTrayIcon;
    bool skipSlowFilesystems = defaults::skipSlowFilesystems;
};

struct ValidatedSettings {
    Settings settings;
    /// One line per value that was invalid and replaced by its default.
    QStringList warnings;
};

enum class BaseDirectoryProblem {
    /// Not configured and $XDG_RUNTIME_DIR is not set.
    NoRuntimeDirectory,
    NotAbsolute,
    /// Exists but is not a directory.
    NotADirectory,
    /// Can't be written (or created) by the user.
    NotWritable,
};

/// The base directory to use: @p configured if set, else
/// $XDG_RUNTIME_DIR/dolphin-restic-mount. Only checks the form (absolute).
[[nodiscard]] std::expected<QString, BaseDirectoryProblem> resolveBaseDirectory(const QString &configured, const QString &runtimeDir);

/// Like resolveBaseDirectory(), and also checks that the directory is (or
/// can be created as) a directory the user can write. For the settings dialog.
[[nodiscard]] std::expected<QString, BaseDirectoryProblem> checkBaseDirectory(const QString &configured, const QString &runtimeDir);

/**
 * Validates hand-edited values: an invalid value (relative base directory,
 * relative restic path, negative timeout, check interval out of range) is
 * replaced by its default and reported in `warnings`.
 */
[[nodiscard]] ValidatedSettings validateSettings(const RawSettings &raw, const QString &runtimeDir);

} // namespace resticmount
