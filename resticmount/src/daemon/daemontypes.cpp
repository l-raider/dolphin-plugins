// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "daemontypes.h"

namespace resticmount
{

QString dbusErrorName(RequestError error)
{
    const auto name = [error]() -> QLatin1String {
        switch (error) {
        case RequestError::NotARepository:
            return QLatin1String("NotARepository");
        case RequestError::InsideMount:
            return QLatin1String("InsideMount");
        case RequestError::NoBaseDirectory:
            return QLatin1String("NoBaseDirectory");
        case RequestError::AlreadyInProgress:
            return QLatin1String("AlreadyInProgress");
        case RequestError::AlreadyMounted:
            return QLatin1String("AlreadyMounted");
        case RequestError::NotMounted:
            return QLatin1String("NotMounted");
        case RequestError::Canceled:
            return QLatin1String("Canceled");
        case RequestError::WrongPassword:
            return QLatin1String("WrongPassword");
        case RequestError::ResticFailed:
            return QLatin1String("ResticFailed");
        case RequestError::ResticUnusable:
            return QLatin1String("ResticUnusable");
        case RequestError::MountPointFailed:
            return QLatin1String("MountPointFailed");
        case RequestError::ShuttingDown:
            break;
        }
        return QLatin1String("ShuttingDown");
    }();
    return QLatin1String("org.kde.DolphinResticMount.Error.") + name;
}

} // namespace resticmount
