// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "dbusservice.h"

#include "messages.h"
#include "mountmanager.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>

namespace resticmount
{
namespace
{
/// Sends the delayed reply for @p request.
void sendReply(const QDBusConnection &connection, const QDBusMessage &request, const std::expected<QString, RequestError> &result, bool withValue)
{
    if (result) {
        connection.send(withValue ? request.createReply(*result) : request.createReply());
    } else {
        connection.send(request.createErrorReply(dbusErrorName(result.error()), messages::requestErrorText(result.error())));
    }
}
} // namespace

DBusService::DBusService(MountManager &manager, QObject *parent)
    : QObject(parent)
    , m_manager(manager)
{
}

QString DBusService::Mount(const QString &repository, const QString &parentWindow, const QString &activationToken)
{
    setDelayedReply(true);
    m_manager.mount(repository,
                    ParentWindow{.handle = parentWindow, .activationToken = activationToken},
                    [connection = connection(), request = message()](const std::expected<QString, RequestError> &result) {
                        sendReply(connection, request, result, true);
                    });
    return {};
}

void DBusService::Unmount(const QString &mountPoint, const QString &parentWindow, const QString &activationToken)
{
    setDelayedReply(true);
    m_manager.unmount(mountPoint,
                      ParentWindow{.handle = parentWindow, .activationToken = activationToken},
                      [connection = connection(), request = message()](const std::expected<QString, RequestError> &result) {
                          sendReply(connection, request, result, false);
                      });
}

QVariantMap DBusService::ListMounts() const
{
    QVariantMap out;
    for (const MountRecord &record : m_manager.mounts()) {
        if (record.state == MountState::Mounted) {
            out.insert(record.mountPoint, record.repository);
        }
    }
    return out;
}

bool releaseServiceName(QDBusConnection &bus, const std::function<bool()> &isIdle)
{
    const QString name = QString::fromLatin1(dbusServiceName);
    (void)bus.unregisterService(name);
    QCoreApplication::processEvents();
    if (isIdle()) {
        return true;
    }
    if (!bus.registerService(name)) {
        // A new daemon was already started for a later call: both now
        // serve their own mounts until they are idle.
        qWarning("dolphin-restic-mountd: a request arrived while quitting, but %s is taken", dbusServiceName);
    }
    return false;
}

} // namespace resticmount
