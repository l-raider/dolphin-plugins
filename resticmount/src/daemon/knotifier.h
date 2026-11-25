// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "services.h"

#include <QHash>
#include <QObject>
#include <QPointer>

class KNotification;

namespace resticmount
{

/// The notifyrc component (data/dolphin-restic-mount.notifyrc).
inline constexpr auto notifyComponent = "dolphin-restic-mount";

/// Notifications through KNotification (configurable in System Settings).
class KNotifier final : public Notifier
{
public:
    KNotifier() = default;
    ~KNotifier() override;
    KNotifier(const KNotifier &) = delete;
    KNotifier &operator=(const KNotifier &) = delete;
    KNotifier(KNotifier &&) = delete;
    KNotifier &operator=(KNotifier &&) = delete;

    [[nodiscard]] Id mounting(const QString &repository, std::function<void()> onCancel) override;
    void close(Id id) override;
    void wrongPassword(const QString &repository) override;
    void locked(const QString &repository, const QString &details, std::function<void()> onMountWithoutLock, std::function<void()> onClosed) override;
    void resticError(const QString &repository, const QString &details) override;
    void mountedWithoutLock(const QString &repository) override;
    void unexpectedUnmount(const QString &repository) override;
    [[nodiscard]] Id idleWarning(const QString &repository, std::chrono::seconds remaining, std::function<void()> onKeepMounted) override;

    /// Whether @p id is still shown (not closed by us, the user or the server).
    [[nodiscard]] bool isShown(Id id) const;

private:
    KNotification *send(const QString &event, const QString &title, const QString &text, bool persistent);
    Id track(KNotification *notification);

    QHash<Id, QPointer<KNotification>> m_open;
    Id m_nextId = 1;
    /// Context of the notifications' connections: a notification can outlive
    /// the notifier, and its handlers must not run after it is gone.
    QObject m_context;
};

} // namespace resticmount
