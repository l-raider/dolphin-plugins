// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "resticmountaction.h"

#include "kiofuse.h"
#include "loadsettings.h"
#include "mountinfo.h"
#include "mountpoint.h"
#include "parentwindowrequest.h"
#include "repocheck.h"
#include "resticmountsettings.h"
#include "statefile.h"

#include <KFileItem>
#include <KIO/JobUiDelegateFactory>
#include <KIO/OpenUrlJob>
#include <KLocalizedString>

#include <QAction>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QFileInfo>
#include <QIcon>
#include <QMessageBox>
#include <QUrl>

namespace resticmount
{
namespace
{
const auto daemonService = QStringLiteral("org.kde.DolphinResticMount");
const auto daemonPath = QStringLiteral("/org/kde/DolphinResticMount");
const auto daemonErrorPrefix = QStringLiteral("org.kde.DolphinResticMount.Error.");
} // namespace

bool skipSlowFilesystemsSetting()
{
    ResticMountSettings settings(KSharedConfig::openConfig(QString::fromLatin1(configFileName)));
    settings.load();
    return settings.skipSlowFilesystems();
}

ResticMountAction::ResticMountAction(QObject *parent, const QVariantList &args)
    : KAbstractFileItemActionPlugin(parent)
    , m_mountInfoPath(QString::fromLatin1(procSelfMountInfo))
{
    Q_UNUSED(args)
}

void ResticMountAction::setMountInfoPath(const QString &path)
{
    m_mountInfoPath = path;
}

std::optional<MenuInput> ResticMountAction::menuInputFor(const KFileItemListProperties &fileItemInfos) const
{
    const KFileItemList items = fileItemInfos.items();
    if (items.size() != 1 || !items.first().isDir()) {
        return std::nullopt;
    }
    const KFileItem &item = items.first();
    const std::vector<MountEntry> table = readMountInfo(m_mountInfoPath);
    std::vector<MountRecord> mounts = confirmedMounts(readStateFile(stateFilePath(runtimeDirFromEnvironment())), table);
    bool isLocal = false;
    const QUrl url = item.mostLocalUrl(&isLocal);
    QString path;
    bool slow = true;
    bool skipSlow = false;
    if (isLocal) {
        path = url.toLocalFile();
        // KIO counts every FUSE mount (sshfs, rclone, kio-fuse, our own
        // mounts) as slow. isSlow() is deprecated since KF 6.32; its
        // replacement doesn't exist at the 6.13 floor.
        QT_WARNING_PUSH
        QT_WARNING_DISABLE_DEPRECATED
        slow = item.isSlow();
        QT_WARNING_POP
        // Read only for slow folders, so local folders don't pay for it.
        skipSlow = slow && skipSlowFilesystemsSetting();
    } else {
        // A network folder (smb://, sftp://, …): look at it through
        // kio-fuse, which makes it a local path that restic can use.
        if (!isNetworkUrl(url)) {
            return std::nullopt;
        }
        skipSlow = skipSlowFilesystemsSetting();
        // Skipping slow folders still shows "Open"/"Unmount" for a mounted
        // repository; only then is kio-fuse worth asking.
        if (skipSlow && !anyRepositoryOnKioFuse(mounts, table)) {
            return std::nullopt;
        }
        const std::optional<QString> local = kioFuseLocalPath(url, m_kioFuseTimeout);
        if (!local) {
            return std::nullopt;
        }
        path = *local;
    }
    return MenuInput{
        .path = path,
        .canonicalPath = QFileInfo(path).canonicalFilePath(),
        .isSlow = slow,
        .skipSlowFilesystems = skipSlow,
        .mounts = std::move(mounts),
    };
}

void ResticMountAction::setKioFuseTimeout(std::chrono::milliseconds timeout)
{
    m_kioFuseTimeout = timeout;
}

QList<QAction *> ResticMountAction::actions(const KFileItemListProperties &fileItemInfos, QWidget *parentWidget)
{
    // QMenu doesn't take ownership and Plasma's folder view passes no parent
    // widget: drop the previous menu's actions now (that menu has closed).
    for (const QPointer<QAction> &action : std::as_const(m_actions)) {
        delete action;
    }
    m_actions.clear();

    const auto input = menuInputFor(fileItemInfos);
    if (!input) {
        return {};
    }
    const MenuDecision decision = decideMenu(*input, [](const QString &path) {
        return isResticRepo(path) == RepoCheck::Repo;
    });

    QList<QAction *> result;
    if (!decision.mountRepository.isEmpty()) {
        QAction *mount = makeAction(QStringLiteral("preferences-system-backup"), i18nc("@action:inmenu", "Mount restic repository"), parentWidget);
        connect(mount, &QAction::triggered, this, [this, path = decision.mountRepository, parent = QPointer<QWidget>(parentWidget)] {
            callDaemon(QStringLiteral("Mount"), path, parent);
        });
        result << mount;
    }
    if (!decision.openMountPoint.isEmpty()) {
        QAction *open = makeAction(QStringLiteral("document-open-folder"), i18nc("@action:inmenu", "Open mounted repository"), parentWidget);
        connect(open, &QAction::triggered, this, [mountPoint = decision.openMountPoint, parent = QPointer<QWidget>(parentWidget)] {
            auto *job = new KIO::OpenUrlJob(QUrl::fromLocalFile(mountPoint), QStringLiteral("inode/directory"));
            job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, parent));
            job->start();
        });
        result << open;
    }
    if (!decision.unmountMountPoint.isEmpty()) {
        QAction *unmount = makeAction(QStringLiteral("media-eject"), i18nc("@action:inmenu", "Unmount restic repository"), parentWidget);
        connect(unmount, &QAction::triggered, this, [this, mountPoint = decision.unmountMountPoint, parent = QPointer<QWidget>(parentWidget)] {
            callDaemon(QStringLiteral("Unmount"), mountPoint, parent);
        });
        result << unmount;
    }
    return result;
}

QAction *ResticMountAction::makeAction(const QString &icon, const QString &text, QWidget *parentWidget)
{
    auto *action = new QAction(QIcon::fromTheme(icon), text, parentWidget != nullptr ? static_cast<QObject *>(parentWidget) : this);
    m_actions << action;
    return action;
}

void ResticMountAction::callDaemon(const QString &method, const QString &path, QWidget *parentWidget)
{
    QPointer<QWidget> parent(parentWidget);
    QPointer<ResticMountAction> self(this);
    ParentWindowRequest::start(parentWidget, [self, parent, method, path](const ParentWindowInfo &info) {
        if (!self) {
            return;
        }
        QDBusMessage message = QDBusMessage::createMethodCall(daemonService, daemonPath, daemonService, method);
        message.setArguments({path, info.handle, info.activationToken});
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, callTimeoutMs), self);
        connect(watcher, &QDBusPendingCallWatcher::finished, self, [parent](QDBusPendingCallWatcher *w) {
            w->deleteLater();
            const QDBusMessage reply = w->reply();
            // The daemon's own errors were already shown as notifications;
            // only "can't reach the daemon" is ours to report.
            if (reply.type() != QDBusMessage::ErrorMessage || reply.errorName().startsWith(daemonErrorPrefix)) {
                return;
            }
            auto *box = new QMessageBox(QMessageBox::Warning,
                                        i18nc("@title:window", "restic Mount"),
                                        i18nc("@info", "The restic mount service could not be reached: %1", reply.errorMessage()),
                                        QMessageBox::Ok,
                                        parent);
            box->setObjectName(QStringLiteral("daemonUnreachable"));
            box->setAttribute(Qt::WA_DeleteOnClose);
            box->open();
        });
    });
}

} // namespace resticmount
