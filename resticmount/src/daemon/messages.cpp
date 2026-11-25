// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "messages.h"

#include <KLocalizedString>

#include <optional>

namespace resticmount::messages
{

QString passwordDialogMessage(AuthStep::DialogReason reason)
{
    switch (reason) {
    case AuthStep::DialogReason::StoredRejected:
        return i18nc("@info", "The remembered password was not accepted. Enter the current password; tick “Remember password” to replace it.");
    case AuthStep::DialogReason::WrongPassword:
        return i18nc("@info", "Wrong password. Please try again.");
    case AuthStep::DialogReason::None:
        break;
    }
    return {};
}

QString passwordPrompt(const QString &repository)
{
    return xi18nc("@info", "Enter the password for the restic repository <filename>%1</filename>:", repository);
}

QString binaryErrorTitle(BinaryProblem problem)
{
    switch (problem) {
    case BinaryProblem::NotFoundInPath:
    case BinaryProblem::NotAbsolute:
    case BinaryProblem::Missing:
        return i18nc("@title:window", "restic not found");
    case BinaryProblem::NotAFile:
    case BinaryProblem::NotExecutable:
    case BinaryProblem::VersionFailed:
        return i18nc("@title:window", "restic can't be run");
    case BinaryProblem::TooOld:
        break;
    }
    return i18nc("@title:window", "restic is too old");
}

QString binaryErrorExplanation(const BinaryError &error)
{
    switch (error.problem) {
    case BinaryProblem::NotFoundInPath:
        return i18nc("@info", "No program called restic was found in PATH, and ResticExecutable is not set.");
    case BinaryProblem::NotAbsolute:
        return i18nc("@info", "The restic program configured in ResticExecutable is not an absolute path: %1", error.path);
    case BinaryProblem::Missing:
        return i18nc("@info", "The restic program configured in ResticExecutable does not exist: %1", error.path);
    case BinaryProblem::NotAFile:
        return i18nc("@info", "The restic program is not a file: %1", error.path);
    case BinaryProblem::NotExecutable:
        return i18nc("@info", "The restic program is not executable: %1", error.path);
    case BinaryProblem::VersionFailed:
        if (error.detail.isEmpty()) {
            return i18nc("@info", "Running “%1 version” failed or did not finish.", error.path);
        }
        return i18nc("@info", "“%1 version” printed something unexpected: %2", error.path, error.detail);
    case BinaryProblem::TooOld:
        break;
    }
    return i18nc("@info %1 path, %2 version output, %3 minimum version",
                 "%1 is too old (%2). At least restic %3 is needed.",
                 error.path,
                 error.detail,
                 QStringLiteral("%1.%2.%3").arg(minimumResticVersion.major).arg(minimumResticVersion.minor).arg(minimumResticVersion.patch));
}

QString binaryErrorFix(const QString &configPath)
{
    return i18nc("@info",
                 "To fix this, set the full path of the restic program in %1, in the group [Mount], for example:\n\n"
                 "[Mount]\nResticExecutable=/usr/bin/restic\n\n"
                 "Or choose the program with Browse….",
                 configPath);
}

QString resticFailure(ResticExit exit, const QString &errorOutput)
{
    QString summary;
    switch (exit) {
    case ResticExit::RepoMissing:
        summary = i18nc("@info", "The repository does not exist.");
        break;
    case ResticExit::Locked:
        summary = i18nc("@info", "The repository is locked by another restic process, or can't be locked (read-only).");
        break;
    case ResticExit::WrongPassword:
        summary = i18nc("@info", "The password is incorrect.");
        break;
    case ResticExit::Crashed:
        summary = i18nc("@info", "restic stopped unexpectedly.");
        break;
    case ResticExit::Success:
    case ResticExit::Failed:
        summary = i18nc("@info", "restic could not mount the repository.");
        break;
    }
    if (errorOutput.isEmpty()) {
        return summary;
    }
    return summary + QLatin1Char('\n') + errorOutput;
}

QString busyUnmountText(const QString &mountPoint, const std::vector<ProcessUse> &users)
{
    // Joined as markup (KLocalizedString substitutions keep it): a plain
    // QString with "<nl/>" in it would be escaped and shown as text.
    std::optional<KLocalizedString> list;
    for (const ProcessUse &use : users) {
        const KLocalizedString line = use.name.isEmpty() ? kxi18nc("@item process without a name", "process %1").subs(use.pid)
                                                         : kxi18nc("@item %1 program name, %2 process id", "%1 (process %2)").subs(use.name).subs(use.pid);
        list = list ? kxi18nc("@info list of programs, one per line", "%1<nl/>%2").subs(*list).subs(line) : line;
    }
    return kxi18nc("@info", "<filename>%1</filename> is still in use by:<nl/>%2<nl/><nl/>Unmounting anyway may make these programs fail.")
        .subs(mountPoint)
        .subs(list.value_or(KLocalizedString()))
        .toString();
}

QString requestErrorText(RequestError error)
{
    switch (error) {
    case RequestError::NotARepository:
        return i18nc("@info", "This folder is not a restic repository.");
    case RequestError::InsideMount:
        return i18nc("@info", "Repositories inside a mounted repository can't be mounted.");
    case RequestError::NoBaseDirectory:
        return i18nc("@info", "No mount folder: $XDG_RUNTIME_DIR is not set and BaseDirectory is not configured.");
    case RequestError::AlreadyInProgress:
        return i18nc("@info", "This repository is already being mounted.");
    case RequestError::AlreadyMounted:
        return i18nc("@info", "This repository is already mounted.");
    case RequestError::NotMounted:
        return i18nc("@info", "This folder is not a mounted restic repository.");
    case RequestError::Canceled:
        return i18nc("@info", "Cancelled.");
    case RequestError::WrongPassword:
        return i18nc("@info", "The password was wrong.");
    case RequestError::ResticFailed:
        return i18nc("@info", "restic could not mount the repository.");
    case RequestError::ResticUnusable:
        return i18nc("@info", "The restic program can't be used.");
    case RequestError::MountPointFailed:
        return i18nc("@info", "The mount folder could not be created.");
    case RequestError::ShuttingDown:
        break;
    }
    return i18nc("@info", "The restic mount service is shutting down.");
}

QString idleWarningText(const QString &repository, std::chrono::seconds remaining)
{
    return xi18ncp("@info",
                   "<filename>%2</filename> has not been used for a while and will be unmounted in %1 second.",
                   "<filename>%2</filename> has not been used for a while and will be unmounted in %1 seconds.",
                   static_cast<int>(remaining.count()),
                   repository);
}

} // namespace resticmount::messages
