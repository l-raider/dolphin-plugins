// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "knotifier.h"

#include "messages.h"

#include <KLocalizedString>
#include <KNotification>

#include <utility>

namespace resticmount
{

KNotifier::~KNotifier()
{
    // A copy: closing emits closed(), which would change m_open.
    const QList<QPointer<KNotification>> open = m_open.values();
    for (const QPointer<KNotification> &notification : open) {
        if (notification) {
            notification->close();
        }
    }
}

KNotification *KNotifier::send(const QString &event, const QString &title, const QString &text, bool persistent)
{
    auto *notification = new KNotification(event, persistent ? KNotification::Persistent : KNotification::CloseOnTimeout);
    notification->setComponentName(QString::fromLatin1(notifyComponent));
    notification->setTitle(title);
    notification->setText(text);
    notification->setIconName(QStringLiteral("preferences-system-backup"));
    return notification;
}

Notifier::Id KNotifier::track(KNotification *notification)
{
    const Id id = m_nextId++;
    m_open.insert(id, notification);
    QObject::connect(notification, &KNotification::closed, &m_context, [this, id] {
        m_open.remove(id);
    });
    notification->sendEvent();
    return id;
}

Notifier::Id KNotifier::mounting(const QString &repository, std::function<void()> onCancel)
{
    KNotification *n = send(QStringLiteral("mounting"), i18nc("@title", "Mounting restic Repository"), repository, true);
    KNotificationAction *cancel = n->addAction(i18nc("@action:button", "Cancel"));
    QObject::connect(cancel, &KNotificationAction::activated, &m_context, std::move(onCancel));
    return track(n);
}

bool KNotifier::isShown(Id id) const
{
    return m_open.contains(id);
}

void KNotifier::close(Id id)
{
    if (const QPointer<KNotification> n = m_open.take(id)) {
        n->close();
    }
}

void KNotifier::wrongPassword(const QString &repository)
{
    send(QStringLiteral("wrongPassword"),
         i18nc("@title", "Wrong Password"),
         xi18nc("@info", "<filename>%1</filename> was not mounted: the password was wrong.", repository),
         false)
        ->sendEvent();
}

void KNotifier::locked(const QString &repository, const QString &details, std::function<void()> onMountWithoutLock, std::function<void()> onClosed)
{
    KNotification *n = send(QStringLiteral("locked"), i18nc("@title", "Repository Locked"), repository + QLatin1Char('\n') + details, false);
    KNotificationAction *action = n->addAction(i18nc("@action:button", "Mount without Lock"));
    QObject::connect(action, &KNotificationAction::activated, &m_context, std::move(onMountWithoutLock));
    QObject::connect(n, &KNotification::closed, &m_context, std::move(onClosed));
    n->sendEvent();
}

void KNotifier::resticError(const QString &repository, const QString &details)
{
    send(QStringLiteral("resticError"), i18nc("@title", "Could Not Mount restic Repository"), repository + QLatin1Char('\n') + details, false)->sendEvent();
}

void KNotifier::mountedWithoutLock(const QString &repository)
{
    send(QStringLiteral("mountedWithoutLock"),
         i18nc("@title", "Mounted without Lock"),
         xi18nc("@info",
                "<filename>%1</filename> is mounted without a restic lock: restic can't lock repositories in this location (it can't change file "
                "permissions there). Don't run <command>restic prune</command> on it while it is mounted.",
                repository),
         false)
        ->sendEvent();
}

void KNotifier::unexpectedUnmount(const QString &repository)
{
    send(QStringLiteral("unexpectedUnmount"),
         i18nc("@title", "restic Repository Unmounted"),
         xi18nc("@info", "<filename>%1</filename> was unmounted because restic stopped.", repository),
         false)
        ->sendEvent();
}

Notifier::Id KNotifier::idleWarning(const QString &repository, std::chrono::seconds remaining, std::function<void()> onKeepMounted)
{
    KNotification *n =
        send(QStringLiteral("idleWarning"), i18nc("@title", "Unmounting Unused Repository"), messages::idleWarningText(repository, remaining), true);
    KNotificationAction *keep = n->addAction(i18nc("@action:button", "Keep Mounted"));
    QObject::connect(keep, &KNotificationAction::activated, &m_context, std::move(onKeepMounted));
    return track(n);
}

} // namespace resticmount
