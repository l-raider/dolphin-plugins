// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "daemontypes.h"
#include "windowplatform.h"

#include <QString>

class QWidget;

namespace resticmount
{

/// The platform the daemon runs on.
[[nodiscard]] WindowPlatform currentWindowPlatform();

/**
 * Makes @p dialog a child of the Dolphin window in @p parent and gives it
 * focus with the activation token (§2 "Dialog placement"): on Wayland the
 * handle is an xdg-foreign handle, on X11 a decimal window id. Call before
 * showing the dialog.
 */
void applyParentWindow(QWidget *dialog, const ParentWindow &parent, WindowPlatform platform = currentWindowPlatform());

} // namespace resticmount
