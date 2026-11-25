// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "windowplatform.h"

namespace resticmount
{

WindowPlatform windowPlatformFor(const QString &qpaPlatformName)
{
    if (qpaPlatformName.startsWith(QLatin1String("wayland"))) {
        return WindowPlatform::Wayland;
    }
    if (qpaPlatformName == QLatin1String("xcb")) {
        return WindowPlatform::X11;
    }
    return WindowPlatform::Other;
}

} // namespace resticmount
