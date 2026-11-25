// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "loadsettings.h"

#include "resticmountsettings.h"

namespace resticmount
{

RawSettings rawSettings(const ResticMountSettings &skeleton)
{
    return RawSettings{
        .baseDirectory = skeleton.baseDirectory(),
        .openAfterMount = skeleton.openAfterMount(),
        .resticExecutable = skeleton.resticExecutable(),
        .noLock = skeleton.noLock(),
        .idleTimeoutMinutes = skeleton.timeoutMinutes(),
        .checkIntervalSeconds = skeleton.checkIntervalSeconds(),
        .warnBeforeUnmount = skeleton.warnBeforeUnmount(),
        .showTrayIcon = skeleton.showIcon(),
        .skipSlowFilesystems = skeleton.skipSlowFilesystems(),
    };
}

ValidatedSettings loadSettings(const KSharedConfig::Ptr &config, const QString &runtimeDir)
{
    config->reparseConfiguration();
    ResticMountSettings skeleton(config);
    skeleton.load();
    return validateSettings(rawSettings(skeleton), runtimeDir);
}

QString runtimeDirFromEnvironment()
{
    return qEnvironmentVariable("XDG_RUNTIME_DIR");
}

} // namespace resticmount
