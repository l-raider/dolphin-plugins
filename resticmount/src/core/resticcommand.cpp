// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "resticcommand.h"

namespace resticmount
{
namespace
{
constexpr int exitRepoMissing = 10;
constexpr int exitLocked = 11;
constexpr int exitWrongPassword = 12;
} // namespace

QStringList mountArguments(const MountCommand &command)
{
    QStringList args{QStringLiteral("--repo=local:") + command.repository};
    if (command.noPassword) {
        args << QStringLiteral("--insecure-no-password");
    }
    if (command.noLock) {
        args << QStringLiteral("--no-lock");
    }
    args << QStringLiteral("mount") << QStringLiteral("--") << command.mountPoint;
    return args;
}

QProcessEnvironment resticEnvironment(const QProcessEnvironment &base)
{
    QProcessEnvironment env = base;
    const QLatin1String prefix("RESTIC_");
    const QLatin1String kept(keptResticVariable);
    for (const QString &key : base.keys()) {
        if (key.startsWith(prefix) && key != kept) {
            env.remove(key);
        }
    }
    return env;
}

ResticExit classifyExit(int exitCode, bool crashed)
{
    if (crashed) {
        return ResticExit::Crashed;
    }
    switch (exitCode) {
    case 0:
        return ResticExit::Success;
    case exitRepoMissing:
        return ResticExit::RepoMissing;
    case exitLocked:
        return ResticExit::Locked;
    case exitWrongPassword:
        return ResticExit::WrongPassword;
    default:
        return ResticExit::Failed;
    }
}

bool isLockFailure(ResticExit exit, const QString &errorOutput)
{
    return exit == ResticExit::Locked || (exit == ResticExit::Failed && errorOutput.contains(QLatin1String("unable to create lock")));
}

} // namespace resticmount
