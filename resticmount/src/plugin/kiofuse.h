// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "mountinfo.h"
#include "statefile.h"

#include <QString>
#include <QUrl>

#include <chrono>
#include <optional>
#include <vector>

namespace resticmount
{

/// How long building the menu waits for kio-fuse by default.
inline constexpr std::chrono::milliseconds kioFuseDefaultTimeout{2000};

/// Whether @p url is on a network location (KIO protocol class ":internet":
/// smb, sftp, ftp, webdav, nfs, …), which kio-fuse can make local.
[[nodiscard]] bool isNetworkUrl(const QUrl &url);

/**
 * The local path at which kio-fuse makes @p url available, below its own
 * FUSE mount in $XDG_RUNTIME_DIR (org.kde.KIOFuse.VFS.mountUrl; D-Bus starts
 * kio-fuse if needed). nullopt if kio-fuse isn't installed, can't reach the
 * URL or doesn't answer within @p timeout. Blocks without running the event
 * loop: it is called while Dolphin builds the context menu.
 */
[[nodiscard]] std::optional<QString> kioFuseLocalPath(const QUrl &url, std::chrono::milliseconds timeout);

/// Whether the repository of one of @p mounts is on a kio-fuse mount in @p table.
[[nodiscard]] bool anyRepositoryOnKioFuse(const std::vector<MountRecord> &mounts, const std::vector<MountEntry> &table);

} // namespace resticmount
