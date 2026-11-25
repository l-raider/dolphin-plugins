// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

// dolphin-restic-mountd: owns the restic mounts started from Dolphin's
// context menu (§1). Started on demand by D-Bus; quits when nothing is
// mounted. Only wiring here (excluded from coverage); the parts are tested.

#include "configfilewatcher.h"
#include "dbusservice.h"
#include "knotifier.h"
#include "kwalletpasswordstore.h"
#include "lifetime.h"
#include "loadsettings.h"
#include "mountmanager.h"
#include "procmounttable.h"
#include "resticmountsettings.h"
#include "settingsdialog.h"
#include "systemservices.h"
#include "traycontroller.h"
#include "unixsignals.h"
#include "version.h"
#include "widgetmountui.h"

#include <KLocalizedString>

#include <QApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QStandardPaths>

#include <array>
#include <csignal>

using namespace resticmount;

int main(int argc, char **argv)
{
    // Before anything holds a password (§2 hardening).
    if (!makeNonDumpable()) {
        qWarning("prctl(PR_SET_DUMPABLE, 0) failed");
    }

    const QApplication app(argc, argv);
    // Only Lifetime decides when to quit: no window closing, and no
    // QEventLoopLocker (held by e.g. notifications and KIO jobs) being released.
    QApplication::setQuitOnLastWindowClosed(false);
    QCoreApplication::setQuitLockEnabled(false);
    // Again: startup hooks of linked frameworks (KCrash, pulled in by KIO)
    // run in the QApplication constructor and make the process dumpable.
    if (!makeNonDumpable()) {
        qWarning("prctl(PR_SET_DUMPABLE, 0) failed");
    }
    QApplication::setApplicationName(QStringLiteral("dolphin-restic-mountd"));
    QApplication::setApplicationVersion(QString::fromLatin1(versionString));
    KLocalizedString::setApplicationDomain(QByteArrayLiteral("dolphin_resticmount"));

    const QString runtimeDir = runtimeDirFromEnvironment();
    const QString configName = QString::fromLatin1(configFileName);
    const QString configPath = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QLatin1Char('/') + configName;
    const KSharedConfig::Ptr config = KSharedConfig::openConfig(configName);

    KWalletPasswordStore wallet;
    FallbackPasswordStore passwords(wallet);
    ProcMountTable mountTable;
    WidgetMountUi ui(configPath);
    KNotifier notifier;
    KioUrlOpener opener;
    FuseUnmounter unmounter;

    MountManager manager(ManagerServices{
        .mountTable = mountTable,
        .passwords = passwords,
        .ui = ui,
        .notifier = notifier,
        .opener = opener,
        .unmounter = unmounter,
        .loadSettings =
            [config, runtimeDir] {
                ValidatedSettings v = loadSettings(config, runtimeDir);
                for (const QString &warning : std::as_const(v.warnings)) {
                    qWarning("%s: %s", configFileName, qPrintable(warning));
                }
                return v;
            },
        .saveResticExecutable =
            [config](const QString &path) {
                ResticMountSettings skeleton(config);
                skeleton.load();
                skeleton.setResticExecutable(path);
                skeleton.save();
            },
        .checkBinary =
            [](const QString &configured) {
                return checkResticBinary(configured);
            },
        .processesUsing =
            [](const QString &dir, std::span<const pid_t> ignore, std::optional<quint64> watchedDevice) {
                return processesUsing(dir, ignore, QStringLiteral("/proc"), watchedDevice);
            },
        .runtimeDir = runtimeDir,
    });

    // Own the D-Bus name before touching any mount: a second instance (e.g.
    // started by hand) must exit here, not "clean up" the running daemon's
    // mounts. Calls are only handled once the event loop runs, after the
    // cleanup below.
    QDBusConnection bus = QDBusConnection::sessionBus();
    DBusService service(manager);
    if (!bus.registerObject(QString::fromLatin1(dbusObjectPath), &service, QDBusConnection::ExportAllSlots)
        || !bus.registerService(QString::fromLatin1(dbusServiceName))) {
        qWarning("dolphin-restic-mountd: can't register %s on the session bus (already running?)", dbusServiceName);
        return 1;
    }
    manager.cleanupLeftovers();

    Lifetime lifetime;
    QObject::connect(&manager, &MountManager::mountsChanged, &lifetime, [&] {
        lifetime.setIdle(manager.isIdle());
    });

    TrayController tray(manager);
    ResticMountSettings dialogSkeleton(config);
    QObject::connect(&tray, &TrayController::settingsRequested, &manager, [&] {
        if (KConfigDialog::showDialog(QString::fromLatin1(SettingsDialog::dialogName))) {
            return;
        }
        dialogSkeleton.load();
        auto *dialog = new SettingsDialog(&dialogSkeleton,
                                          SettingsDialog::Services{
                                              .passwords = passwords,
                                              .runtimeDir = runtimeDir,
                                              .checkBinary =
                                                  [](const QString &configured) {
                                                      return checkResticBinary(configured);
                                                  },
                                          });
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        lifetime.hold();
        QObject::connect(dialog, &QObject::destroyed, &lifetime, &Lifetime::release);
        QObject::connect(dialog, &KConfigDialog::settingsChanged, &manager, &MountManager::applySettings);
        dialog->show();
    });

    ConfigFileWatcher configWatcher(configPath);
    QObject::connect(&configWatcher, &ConfigFileWatcher::changed, &manager, &MountManager::applySettings);

    constexpr std::array handled{SIGTERM, SIGINT, SIGHUP};
    const UnixSignals signals(handled);
    QObject::connect(&signals, &UnixSignals::received, &manager, [&manager](int signal) {
        qInfo("dolphin-restic-mountd: signal %d, unmounting everything", signal);
        manager.shutdown();
    });
    QObject::connect(&manager, &MountManager::shutdownFinished, &app, &QApplication::quit);

    QObject::connect(&lifetime, &Lifetime::quitRequested, &app, [&bus, &manager] {
        // Release the name first: a Mount call arriving now starts a new
        // daemon. One that arrived just before is handled here.
        if (!releaseServiceName(bus, [&manager] {
                return manager.isIdle();
            })) {
            qInfo("dolphin-restic-mountd: a request arrived while quitting, staying");
            return;
        }
        qInfo("dolphin-restic-mountd: nothing mounted, quitting");
        QApplication::quit();
    });

    return QApplication::exec();
}
