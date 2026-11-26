// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

#include <chrono>
#include <compare>
#include <expected>
#include <functional>
#include <optional>

namespace resticmount
{

struct Version {
    int major = 0;
    int minor = 0;
    int patch = 0;

    friend auto operator<=>(const Version &, const Version &) = default;
};

/// 0.17.0: the first release with --insecure-no-password.
inline constexpr Version minimumResticVersion{0, 17, 0};

/// The version in `restic version` output ("restic 0.19.1 compiled with ...").
[[nodiscard]] std::optional<Version> parseResticVersion(const QString &output);

/// Why a restic binary can't be used.
enum class BinaryProblem {
    /// ResticExecutable is empty and no `restic` was found in PATH.
    NotFoundInPath,
    /// ResticExecutable is not an absolute path.
    NotAbsolute,
    /// The configured path does not exist.
    Missing,
    /// It exists but is not a regular file.
    NotAFile,
    /// It is a file but not executable.
    NotExecutable,
    /// `restic version` failed, hung or printed something unexpected.
    VersionFailed,
    /// Older than minimumResticVersion.
    TooOld,
};

struct BinaryError {
    BinaryProblem problem = BinaryProblem::NotFoundInPath;
    /// The path that was checked (empty for NotFoundInPath).
    QString path;
    /// Version text for TooOld, process output for VersionFailed.
    QString detail;
};

struct ResticBinary {
    QString path;
    Version version;
};

/// Looks up an executable by name in PATH; empty if not found.
using PathLookup = std::function<QString(const QString &name)>;
/// Runs `<program> version` and returns its standard output, or nullopt if
/// it couldn't start, failed or timed out.
using VersionRunner = std::function<std::optional<QString>(const QString &program)>;

/// How long `restic version` may take.
inline constexpr std::chrono::milliseconds versionTimeout{5000};

/// The default PathLookup: QStandardPaths::findExecutable.
[[nodiscard]] QString findInPath(const QString &name);

/// The default VersionRunner: QProcess with versionTimeout; nullopt on a
/// non-zero exit, a crash or a timeout (the process is killed).
[[nodiscard]] std::optional<QString> runVersion(const QString &program, std::chrono::milliseconds timeout = versionTimeout);

/**
 * Resolves the restic binary and checks the file, without running it: found
 * (absolute path, or in PATH when @p configured is empty), a regular file,
 * executable. Returns the path to run.
 */
[[nodiscard]] std::expected<QString, BinaryError> resolveResticBinary(const QString &configured, const PathLookup &lookup = findInPath);

/**
 * Resolves and checks the restic binary (§6b): resolveResticBinary(), then
 * runs `restic version` and checks the version. @p configured is the
 * ResticExecutable setting: empty means "look up restic in PATH".
 */
[[nodiscard]] std::expected<ResticBinary, BinaryError> checkResticBinary(
    const QString &configured,
    const PathLookup &lookup = findInPath,
    const VersionRunner &runner = [](const QString &program) {
        return runVersion(program);
    });

} // namespace resticmount
