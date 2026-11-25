// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "daemontypes.h"
#include "mountinfo.h"
#include "procscanner.h"
#include "resticbinary.h"

#include <QObject>
#include <QString>

#include <chrono>
#include <functional>
#include <optional>
#include <vector>

/**
 * The services MountManager depends on, as interfaces so tests can replace
 * them (fake mount table, fake dialogs, fake notifications). The real
 * implementations live next to this file.
 */
namespace resticmount
{

/// The system mount table, with a change signal.
class MountTable : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    [[nodiscard]] virtual std::vector<MountEntry> entries() const = 0;

Q_SIGNALS:
    /// Something was mounted or unmounted.
    void changed();
};

/// Dialogs the daemon shows. Each answers asynchronously through its callback.
class MountUi
{
public:
    MountUi() = default;
    virtual ~MountUi() = default;
    MountUi(const MountUi &) = delete;
    MountUi &operator=(const MountUi &) = delete;
    MountUi(MountUi &&) = delete;
    MountUi &operator=(MountUi &&) = delete;

    struct PasswordRequest {
        QString repository;
        /// Message shown above the field (empty for the first dialog).
        QString message;
        bool offerRemember = false;
        ParentWindow parent;
    };
    /// nullopt when cancelled.
    using PasswordCallback = std::function<void(std::optional<QString> password, bool remember)>;
    virtual void askPassword(const PasswordRequest &request, PasswordCallback callback) = 0;

    /// Checks a restic binary chosen with Browse (checkResticBinary()).
    using BinaryChecker = std::function<std::expected<ResticBinary, BinaryError>(const QString &path)>;
    /// The usable binary the user picked, or nullopt when cancelled.
    using BinaryCallback = std::function<void(std::optional<ResticBinary>)>;
    /// §6b: explains @p error and offers Browse…/Cancel.
    virtual void resticBinaryError(const BinaryError &error, BinaryChecker checker, const ParentWindow &parent, BinaryCallback callback) = 0;

    /// §5: the mount is in use by @p users. true: "Unmount anyway".
    using BusyCallback = std::function<void(bool unmountAnyway)>;
    virtual void confirmBusyUnmount(const QString &mountPoint, const std::vector<ProcessUse> &users, const ParentWindow &parent, BusyCallback callback) = 0;
};

/// Notifications (§5b).
class Notifier
{
public:
    Notifier() = default;
    virtual ~Notifier() = default;
    Notifier(const Notifier &) = delete;
    Notifier &operator=(const Notifier &) = delete;
    Notifier(Notifier &&) = delete;
    Notifier &operator=(Notifier &&) = delete;

    /// Identifies a notification shown with an action, so it can be closed.
    using Id = int;

    /// "Mounting…" with a Cancel action; closed with close().
    [[nodiscard]] virtual Id mounting(const QString &repository, std::function<void()> onCancel) = 0;
    virtual void close(Id id) = 0;
    /// "Wrong password" after the last dialog.
    virtual void wrongPassword(const QString &repository) = 0;
    /// Locked or read-only repository, with "Mount without lock". @p onClosed
    /// runs when the notification is gone (its action can't be used then).
    virtual void locked(const QString &repository, const QString &details, std::function<void()> onMountWithoutLock, std::function<void()> onClosed) = 0;
    /// Any other restic error.
    virtual void resticError(const QString &repository, const QString &details) = 0;
    /// Mounted with --no-lock because restic can't lock where it is.
    virtual void mountedWithoutLock(const QString &repository) = 0;
    /// restic exited while mounted.
    virtual void unexpectedUnmount(const QString &repository) = 0;
    /// "Unmounting in N s" with "Keep mounted".
    [[nodiscard]] virtual Id idleWarning(const QString &repository, std::chrono::seconds remaining, std::function<void()> onKeepMounted) = 0;
};

/// Opens a folder in the file manager.
class UrlOpener
{
public:
    UrlOpener() = default;
    virtual ~UrlOpener() = default;
    UrlOpener(const UrlOpener &) = delete;
    UrlOpener &operator=(const UrlOpener &) = delete;
    UrlOpener(UrlOpener &&) = delete;
    UrlOpener &operator=(UrlOpener &&) = delete;

    virtual void openFolder(const QString &path, const QString &activationToken) = 0;
};

/// Unmounts FUSE mounts (fusermount3).
class Unmounter
{
public:
    Unmounter() = default;
    virtual ~Unmounter() = default;
    Unmounter(const Unmounter &) = delete;
    Unmounter &operator=(const Unmounter &) = delete;
    Unmounter(Unmounter &&) = delete;
    Unmounter &operator=(Unmounter &&) = delete;

    /// `fusermount3 -u` (lazy: `-uz`). True on success.
    virtual bool unmount(const QString &mountPoint, bool lazy) = 0;
};

} // namespace resticmount
