// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "resticbinary.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

namespace resticmount
{

std::optional<Version> parseResticVersion(const QString &output)
{
    static const QRegularExpression re(QStringLiteral(R"(^restic (\d+)\.(\d+)\.(\d+)\b)"));
    const QRegularExpressionMatch match = re.match(output.trimmed());
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    return Version{match.captured(1).toInt(), match.captured(2).toInt(), match.captured(3).toInt()};
}

QString findInPath(const QString &name)
{
    return QStandardPaths::findExecutable(name);
}

std::optional<QString> runVersion(const QString &program, std::chrono::milliseconds timeout)
{
    QProcess process;
    process.setProgram(program);
    process.setArguments({QStringLiteral("version")});
    process.setStandardInputFile(QProcess::nullDevice());
    process.start();
    if (!process.waitForFinished(static_cast<int>(timeout.count()))) {
        process.kill();
        process.waitForFinished();
        return std::nullopt;
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        return std::nullopt;
    }
    return QString::fromUtf8(process.readAllStandardOutput());
}

std::expected<QString, BinaryError> resolveResticBinary(const QString &configured, const PathLookup &lookup)
{
    QString path = configured;
    if (path.isEmpty()) {
        path = lookup(QStringLiteral("restic"));
        if (path.isEmpty()) {
            return std::unexpected(BinaryError{.problem = BinaryProblem::NotFoundInPath, .path = {}, .detail = {}});
        }
    } else if (!QDir::isAbsolutePath(path)) {
        return std::unexpected(BinaryError{.problem = BinaryProblem::NotAbsolute, .path = path, .detail = {}});
    }

    const QFileInfo info(path);
    if (!info.exists()) {
        return std::unexpected(BinaryError{.problem = BinaryProblem::Missing, .path = path, .detail = {}});
    }
    if (!info.isFile()) {
        return std::unexpected(BinaryError{.problem = BinaryProblem::NotAFile, .path = path, .detail = {}});
    }
    if (!info.isExecutable()) {
        return std::unexpected(BinaryError{.problem = BinaryProblem::NotExecutable, .path = path, .detail = {}});
    }
    return path;
}

std::expected<ResticBinary, BinaryError> checkResticBinary(const QString &configured, const PathLookup &lookup, const VersionRunner &runner)
{
    const auto resolved = resolveResticBinary(configured, lookup);
    if (!resolved) {
        return std::unexpected(resolved.error());
    }
    const QString &path = *resolved;
    const std::optional<QString> output = runner(path);
    if (!output) {
        return std::unexpected(BinaryError{.problem = BinaryProblem::VersionFailed, .path = path, .detail = {}});
    }
    const std::optional<Version> version = parseResticVersion(*output);
    if (!version) {
        return std::unexpected(BinaryError{.problem = BinaryProblem::VersionFailed, .path = path, .detail = output->trimmed()});
    }
    if (*version < minimumResticVersion) {
        return std::unexpected(BinaryError{.problem = BinaryProblem::TooOld, .path = path, .detail = output->trimmed()});
    }
    return ResticBinary{.path = path, .version = *version};
}

} // namespace resticmount
