// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "settings.h"

#include "mountpoint.h"

#include <QDir>
#include <QFileInfo>

namespace resticmount
{

std::expected<QString, BaseDirectoryProblem> resolveBaseDirectory(const QString &configured, const QString &runtimeDir)
{
    if (configured.isEmpty()) {
        const QString dir = runtimeDirectory(runtimeDir);
        if (dir.isEmpty()) {
            return std::unexpected(BaseDirectoryProblem::NoRuntimeDirectory);
        }
        return dir;
    }
    if (!QDir::isAbsolutePath(configured)) {
        return std::unexpected(BaseDirectoryProblem::NotAbsolute);
    }
    return QDir::cleanPath(configured);
}

std::expected<QString, BaseDirectoryProblem> checkBaseDirectory(const QString &configured, const QString &runtimeDir)
{
    auto resolved = resolveBaseDirectory(configured, runtimeDir);
    if (!resolved) {
        return resolved;
    }
    // The directory itself, or the nearest existing ancestor (it will be
    // created below that).
    QFileInfo info(*resolved);
    if (info.exists() && !info.isDir()) {
        return std::unexpected(BaseDirectoryProblem::NotADirectory);
    }
    while (!info.exists()) {
        info = QFileInfo(info.absolutePath());
    }
    if (!info.isDir()) {
        return std::unexpected(BaseDirectoryProblem::NotADirectory);
    }
    if (!info.isWritable()) {
        return std::unexpected(BaseDirectoryProblem::NotWritable);
    }
    return resolved;
}

ValidatedSettings validateSettings(const RawSettings &raw, const QString &runtimeDir)
{
    ValidatedSettings out;
    Settings &s = out.settings;

    auto base = resolveBaseDirectory(raw.baseDirectory, runtimeDir);
    if (!base && base.error() == BaseDirectoryProblem::NotAbsolute) {
        out.warnings << QStringLiteral("BaseDirectory=%1 is not an absolute path; using the default").arg(raw.baseDirectory);
        base = resolveBaseDirectory(QString(), runtimeDir);
    }
    s.baseDirectory = base.value_or(QString());

    s.resticExecutable = raw.resticExecutable;
    if (!raw.resticExecutable.isEmpty() && !QDir::isAbsolutePath(raw.resticExecutable)) {
        out.warnings << QStringLiteral("ResticExecutable=%1 is not an absolute path; looking up restic in PATH").arg(raw.resticExecutable);
        s.resticExecutable.clear();
    }

    if (raw.idleTimeoutMinutes < 0 || raw.idleTimeoutMinutes > maxIdleTimeoutMinutes) {
        out.warnings << QStringLiteral("TimeoutMinutes=%1 is outside 0..%2; using %3")
                            .arg(raw.idleTimeoutMinutes)
                            .arg(maxIdleTimeoutMinutes)
                            .arg(defaults::idleTimeoutMinutes);
        s.idleTimeout = std::chrono::minutes{defaults::idleTimeoutMinutes};
    } else {
        s.idleTimeout = std::chrono::minutes{raw.idleTimeoutMinutes};
    }

    if (raw.checkIntervalSeconds < minCheckIntervalSeconds || raw.checkIntervalSeconds > maxCheckIntervalSeconds) {
        out.warnings << QStringLiteral("CheckIntervalSeconds=%1 is outside %2..%3; using %4")
                            .arg(raw.checkIntervalSeconds)
                            .arg(minCheckIntervalSeconds)
                            .arg(maxCheckIntervalSeconds)
                            .arg(defaults::checkIntervalSeconds);
        s.checkInterval = std::chrono::seconds{defaults::checkIntervalSeconds};
    } else {
        s.checkInterval = std::chrono::seconds{raw.checkIntervalSeconds};
    }

    s.openAfterMount = raw.openAfterMount;
    s.noLock = raw.noLock;
    s.warnBeforeUnmount = raw.warnBeforeUnmount;
    s.showTrayIcon = raw.showTrayIcon;
    s.skipSlowFilesystems = raw.skipSlowFilesystems;
    return out;
}

} // namespace resticmount
