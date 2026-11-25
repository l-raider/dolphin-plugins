// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "authflow.h"
#include "daemontypes.h"
#include "procscanner.h"
#include "resticbinary.h"
#include "resticcommand.h"

#include <QString>

#include <chrono>
#include <vector>

/// User-visible texts, in one place (translated with ki18n).
namespace resticmount::messages
{

/// The message above the password field for @p reason (empty for None).
[[nodiscard]] QString passwordDialogMessage(AuthStep::DialogReason reason);
/// The password dialog's prompt for @p repository.
[[nodiscard]] QString passwordPrompt(const QString &repository);

/// §6b dialog title for @p problem.
[[nodiscard]] QString binaryErrorTitle(BinaryProblem problem);
/// §6b explanation: what was checked and why it failed.
[[nodiscard]] QString binaryErrorExplanation(const BinaryError &error);
/// §6b "how to fix it in the config file", with the full config path.
[[nodiscard]] QString binaryErrorFix(const QString &configPath);

/// Details for a failed restic run (exit kind + restic's stderr).
[[nodiscard]] QString resticFailure(ResticExit exit, const QString &errorOutput);

/// Busy-unmount dialog text listing @p users.
[[nodiscard]] QString busyUnmountText(const QString &mountPoint, const std::vector<ProcessUse> &users);

/// The text of a D-Bus error reply for @p error.
[[nodiscard]] QString requestErrorText(RequestError error);

/// "Unmounting in N s" text.
[[nodiscard]] QString idleWarningText(const QString &repository, std::chrono::seconds remaining);

} // namespace resticmount::messages
