// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

namespace resticmount
{

/**
 * Whether restic can lock @p repository. restic's local backend makes every
 * file it writes (lock files too) read-only with chmod, and fails the write
 * when chmod fails with anything but a permission error (EPERM/EACCES). Some
 * filesystems reject chmod: kio-fuse on smb:// gives ENOTTY, and restic then
 * retries the lock for many minutes.
 *
 * Probes with a chmod of `config` to its own mode (changes nothing). True
 * when that works or fails like restic tolerates, and when it can't be
 * probed (restic reports those problems itself). EROFS counts as lockable
 * too: restic fails fast there, with its own read-only error.
 */
[[nodiscard]] bool resticCanLock(const QString &repository);

/// Whether restic tolerates chmod failing with @p error (see resticCanLock()).
[[nodiscard]] bool chmodErrorAllowsLocking(int error) noexcept;

} // namespace resticmount
