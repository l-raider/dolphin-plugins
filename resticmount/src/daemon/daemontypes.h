// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

namespace resticmount
{

/// The Dolphin window a request came from: dialogs are parented to it and
/// get focus with the activation token (§2 "Dialog placement").
struct ParentWindow {
    /// xdg-foreign handle on Wayland, decimal window id on X11, or empty.
    QString handle;
    /// xdg-activation token (may be empty).
    QString activationToken;
};

/// Why a Mount/Unmount request didn't succeed. Each maps to a D-Bus error
/// name below org.kde.DolphinResticMount.Error.
enum class RequestError {
    NotARepository,
    /// The repository is inside one of our mounts (no mount inside a mount).
    InsideMount,
    /// No $XDG_RUNTIME_DIR and no BaseDirectory configured.
    NoBaseDirectory,
    AlreadyInProgress,
    AlreadyMounted,
    NotMounted,
    /// The user cancelled (password dialog, binary dialog, busy dialog, Cancel).
    Canceled,
    WrongPassword,
    /// restic failed; details in the notification.
    ResticFailed,
    /// restic can't be used (§6b) and the dialog was cancelled.
    ResticUnusable,
    /// Creating the mount point failed.
    MountPointFailed,
    /// The daemon is shutting down.
    ShuttingDown,
};

/// The D-Bus error name for @p error.
[[nodiscard]] QString dbusErrorName(RequestError error);

} // namespace resticmount
