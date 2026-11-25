// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

namespace resticmount
{

enum class WindowPlatform {
    Wayland,
    X11,
    Other,
};

/// The platform for a Qt platform plugin name ("wayland", "wayland-egl",
/// "xcb", ...), as KWindowSystem decides it.
[[nodiscard]] WindowPlatform windowPlatformFor(const QString &qpaPlatformName);

} // namespace resticmount
