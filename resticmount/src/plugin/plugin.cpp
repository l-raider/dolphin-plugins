// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

// The plugin factory (only the macro; the class lives in resticmountaction.cpp
// so tests can link it).

#include "resticmountaction.h"

#include <KPluginFactory>

K_PLUGIN_CLASS_WITH_JSON(resticmount::ResticMountAction, "resticmountaction.json")

#include "plugin.moc"
