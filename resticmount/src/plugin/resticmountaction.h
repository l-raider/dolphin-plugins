// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "kiofuse.h"
#include "menudecision.h"

#include <KAbstractFileItemActionPlugin>
#include <KFileItemListProperties>

#include <QPointer>

#include <optional>

class QAction;

namespace resticmount
{

/**
 * Dolphin's context-menu entries "Mount restic repository", "Open mounted
 * repository" and "Unmount restic repository" (§3). Building the menu never
 * calls the daemon (so it never blocks Dolphin or starts it): it reads the
 * daemon's state file and the mount table. Network folders (smb://, sftp://,
 * …) are looked at through kio-fuse, the one D-Bus call while building the
 * menu, with a short timeout. The actions call the daemon asynchronously; it
 * reports errors itself, as notifications.
 */
class ResticMountAction : public KAbstractFileItemActionPlugin
{
    Q_OBJECT

public:
    ResticMountAction(QObject *parent, const QVariantList &args);

    QList<QAction *> actions(const KFileItemListProperties &fileItemInfos, QWidget *parentWidget) override;

    /// The menu input for the selection, or nullopt when the plugin doesn't
    /// apply (not exactly one folder that is local or that kio-fuse makes
    /// local).
    [[nodiscard]] std::optional<MenuInput> menuInputFor(const KFileItemListProperties &fileItemInfos) const;

    /// Tests: read this mount table instead of /proc/self/mountinfo.
    void setMountInfoPath(const QString &path);
    /// Tests: wait this long for kio-fuse instead of kioFuseDefaultTimeout.
    void setKioFuseTimeout(std::chrono::milliseconds timeout);

    /// How long the plugin waits for a D-Bus reply (Mount may wait for a
    /// password dialog, so practically forever).
    static constexpr int callTimeoutMs = 24 * 60 * 60 * 1000;

private:
    void callDaemon(const QString &method, const QString &path, QWidget *parentWidget);
    QAction *makeAction(const QString &icon, const QString &text, QWidget *parentWidget);

    QString m_mountInfoPath;
    std::chrono::milliseconds m_kioFuseTimeout = kioFuseDefaultTimeout;
    /// The actions of the last menu, deleted when the next one is built.
    QList<QPointer<QAction>> m_actions;
};

/// [ContextMenu] SkipSlowFilesystems from dolphin-resticmountrc.
[[nodiscard]] bool skipSlowFilesystemsSetting();

} // namespace resticmount
