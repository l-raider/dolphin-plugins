// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "settings.h"

#include <KSharedConfig>

namespace resticmount
{

class ResticMountSettings;

/// The config file name (in $XDG_CONFIG_HOME).
inline constexpr auto configFileName = "dolphin-resticmountrc";

/// The values of @p skeleton, unvalidated.
[[nodiscard]] RawSettings rawSettings(const ResticMountSettings &skeleton);

/// Reads and validates the config file (re-reading it from disk).
[[nodiscard]] ValidatedSettings loadSettings(const KSharedConfig::Ptr &config, const QString &runtimeDir);

/// $XDG_RUNTIME_DIR as a string (empty if unset).
[[nodiscard]] QString runtimeDirFromEnvironment();

} // namespace resticmount
