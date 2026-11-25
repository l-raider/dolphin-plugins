// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "kiofuse.h"

#include <KProtocolInfo>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>

#include <algorithm>

namespace resticmount
{

bool isNetworkUrl(const QUrl &url)
{
    return KProtocolInfo::protocolClass(url.scheme()) == QLatin1String(":internet");
}

std::optional<QString> kioFuseLocalPath(const QUrl &url, std::chrono::milliseconds timeout)
{
    QDBusMessage message = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KIOFuse"),
                                                          QStringLiteral("/org/kde/KIOFuse"),
                                                          QStringLiteral("org.kde.KIOFuse.VFS"),
                                                          QStringLiteral("mountUrl"));
    message << url.toString(QUrl::FullyEncoded);
    const QDBusMessage reply = QDBusConnection::sessionBus().call(message, QDBus::Block, static_cast<int>(timeout.count()));
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().size() != 1) {
        return std::nullopt;
    }
    const QString path = reply.arguments().first().toString();
    if (!QDir::isAbsolutePath(path)) {
        return std::nullopt;
    }
    return QDir::cleanPath(path);
}

bool anyRepositoryOnKioFuse(const std::vector<MountRecord> &mounts, const std::vector<MountEntry> &table)
{
    return std::ranges::any_of(table, [&mounts](const MountEntry &entry) {
        return entry.fsType == QLatin1String("fuse.kio-fuse") && std::ranges::any_of(mounts, [&entry](const MountRecord &mount) {
                   return isSameOrBelow(mount.repository, entry.mountPoint);
               });
    });
}

} // namespace resticmount
