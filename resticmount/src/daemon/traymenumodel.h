// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "statefile.h"

#include <QString>

#include <chrono>
#include <functional>
#include <optional>
#include <vector>

namespace resticmount
{

/// One entry of the tray menu, without any Qt widget code (§5a).
struct TrayItem {
    enum class Kind {
        Open,
        Unmount,
        KeepMounted,
        Pin,
        UnmountAll,
        Settings,
        Separator,
        Submenu,
    };
    Kind kind = Kind::Separator;
    QString text;
    /// The mount the action applies to (empty for UnmountAll/Settings).
    QString mountPoint;
    /// Pin: checked state.
    bool checked = false;
    /// Submenu: its items.
    std::vector<TrayItem> children;
};

/// The tray menu for @p mounts (only Mounted ones are listed).
[[nodiscard]] std::vector<TrayItem> buildTrayMenu(const std::vector<MountRecord> &mounts);

/// Time left until an idle unmount, per mount point.
using RemainingFor = std::function<std::optional<std::chrono::seconds>(const QString &mountPoint)>;

/// Countdown shown when an idle unmount is this close.
inline constexpr std::chrono::minutes tooltipCountdownLead{5};

/// The tooltip: one line per mount, pinned ones marked, the countdown when
/// close (within tooltipCountdownLead).
[[nodiscard]] QString trayToolTip(const std::vector<MountRecord> &mounts, const RemainingFor &remaining);

/// The mount a left-click opens: the only Mounted one, else nullopt (show the menu).
[[nodiscard]] std::optional<QString> singleMount(const std::vector<MountRecord> &mounts);

} // namespace resticmount
