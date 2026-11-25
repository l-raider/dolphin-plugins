// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "menudecision.h"

#include "mountinfo.h"

namespace resticmount
{

MenuDecision decideMenu(const MenuInput &input, const std::function<bool(const QString &path)> &isRepo)
{
    MenuDecision decision;
    for (const MountRecord &mount : input.mounts) {
        if (isSameOrBelow(input.path, mount.mountPoint) || isSameOrBelow(input.canonicalPath, mount.mountPoint)) {
            decision.unmountMountPoint = mount.mountPoint;
            return decision;
        }
    }
    for (const MountRecord &mount : input.mounts) {
        if (!input.canonicalPath.isEmpty() && input.canonicalPath == mount.repository) {
            decision.openMountPoint = mount.mountPoint;
            decision.unmountMountPoint = mount.mountPoint;
            return decision;
        }
    }
    if (input.isSlow && input.skipSlowFilesystems) {
        return decision;
    }
    if (isRepo(input.path)) {
        decision.mountRepository = input.path;
    }
    return decision;
}

} // namespace resticmount
