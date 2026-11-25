// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QDBusConnection>
#include <QDBusContext>
#include <QObject>
#include <QVariantMap>

#include <functional>

namespace resticmount
{

class MountManager;

/// The D-Bus service name and object path.
inline constexpr auto dbusServiceName = "org.kde.DolphinResticMount";
inline constexpr auto dbusObjectPath = "/org/kde/DolphinResticMount";
inline constexpr auto dbusInterfaceName = "org.kde.DolphinResticMount";

/**
 * The org.kde.DolphinResticMount interface. Mount and Unmount answer later
 * (delayed replies): they may wait for a password dialog or for restic.
 */
class DBusService final : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.DolphinResticMount")
public:
    explicit DBusService(MountManager &manager, QObject *parent = nullptr);

public Q_SLOTS:
    /// Mounts @p repository; returns the mount point.
    QString Mount(const QString &repository, const QString &parentWindow, const QString &activationToken);
    /// Unmounts @p mountPoint.
    void Unmount(const QString &mountPoint, const QString &parentWindow, const QString &activationToken);
    /// Mount point → repository of the mounts that are Mounted.
    [[nodiscard]] QVariantMap ListMounts() const;

private:
    MountManager &m_manager;
};

/**
 * Gives up the service name before the idle daemon quits, so a new call
 * starts a new daemon. Calls sent to the name before that are already
 * queued here (the bus delivers them before the reply to ReleaseName):
 * they are handled now, not dropped when the daemon exits. If one made the
 * daemon busy again (a Mount), the name is taken back and false returned:
 * keep running. True: nothing slipped in, quit now.
 */
[[nodiscard]] bool releaseServiceName(QDBusConnection &bus, const std::function<bool()> &isIdle);

} // namespace resticmount
