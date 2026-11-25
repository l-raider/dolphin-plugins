// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

// The Dolphin plugin. Runs twice: offscreen, and as a client of a headless
// KWin (plugin_wayland), where the xdg-foreign export and the activation
// token are real.

#include "fakefilemanager.h"
#include "loadsettings.h"
#include "mountpoint.h"
#include "parentwindowrequest.h"
#include "resticmountaction.h"
#include "statefile.h"

#include <KAbstractFileItemActionPlugin>
#include <KConfigGroup>
#include <KFileItem>
#include <KPluginFactory>
#include <KPluginMetaData>

#include <QAction>
#include <QApplication>
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QMessageBox>
#include <QMutex>
#include <QPluginLoader>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QWidget>

#include <sys/stat.h>

#include <utility>

using namespace resticmount;
using resticmount::test::installFakeFileManager;

/// Stands in for dolphin-restic-mountd on the test bus.
class FakeDaemon final : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.DolphinResticMount")
public:
    struct Call {
        QString method;
        QString path;
        QString handle;
        QString token;
    };
    std::vector<Call> calls;
    bool fail = false;

public Q_SLOTS:
    QString Mount(const QString &repository, const QString &handle, const QString &token)
    {
        calls.push_back({QStringLiteral("Mount"), repository, handle, token});
        if (fail) {
            sendErrorReply(QStringLiteral("org.kde.DolphinResticMount.Error.NotARepository"), QStringLiteral("nope"));
        }
        return QStringLiteral("/m/x");
    }
    void Unmount(const QString &mountPoint, const QString &handle, const QString &token)
    {
        calls.push_back({QStringLiteral("Unmount"), mountPoint, handle, token});
    }
};

/**
 * Stands in for kio-fuse on the test bus. It lives in its own thread on its
 * own connection, so the plugin's blocking call goes over the bus (a call to
 * a service of the caller's own connection would be made directly).
 */
class FakeKioFuse final : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KIOFuse.VFS")
public:
    /// URL → local path; other URLs get kio-fuse's error.
    void setPaths(const QHash<QString, QString> &paths)
    {
        const QMutexLocker lock(&m_mutex);
        m_paths = paths;
    }
    void setDelay(std::chrono::milliseconds delay)
    {
        const QMutexLocker lock(&m_mutex);
        m_delay = delay;
    }
    QStringList takeCalls()
    {
        const QMutexLocker lock(&m_mutex);
        return std::exchange(m_calls, {});
    }

public Q_SLOTS:
    QString mountUrl(const QString &url)
    {
        QMutexLocker lock(&m_mutex);
        m_calls << url;
        const std::chrono::milliseconds delay = m_delay;
        const QString path = m_paths.value(url);
        lock.unlock();
        QThread::sleep(delay);
        if (path.isEmpty()) {
            sendErrorReply(QStringLiteral("org.kde.KIOFuse.VFS.Error.CannotMount"), QStringLiteral("KIOFuse failed to mount ") + url);
        }
        return path;
    }

private:
    QMutex m_mutex;
    QHash<QString, QString> m_paths;
    std::chrono::milliseconds m_delay{0};
    QStringList m_calls;
};

namespace
{
const auto kioFuseConnection = QStringLiteral("fakeKioFuse");

KFileItemListProperties remoteItem(const QString &url)
{
    return KFileItemListProperties({KFileItem(QUrl(url), QStringLiteral("inode/directory"), S_IFDIR)});
}

KFileItemListProperties itemsFor(const QStringList &paths)
{
    KFileItemList items;
    for (const QString &path : paths) {
        items << KFileItem(QUrl::fromLocalFile(path), QStringLiteral("inode/directory"), S_IFDIR);
    }
    return KFileItemListProperties(items);
}

QStringList texts(const QList<QAction *> &actions)
{
    QStringList out;
    for (const QAction *a : actions) {
        out << a->text();
    }
    return out;
}

void makeRepo(const QString &dir)
{
    QDir d;
    d.mkpath(dir + QStringLiteral("/keys"));
    d.mkpath(dir + QStringLiteral("/snapshots"));
    d.mkpath(dir + QStringLiteral("/data"));
    QFile config(dir + QStringLiteral("/config"));
    if (config.open(QIODevice::WriteOnly)) {
        config.write(QByteArray(100, 'c'));
    }
    QFile key(dir + QStringLiteral("/keys/") + QString(64, QLatin1Char('a')));
    if (key.open(QIODevice::WriteOnly)) {
        key.write("k");
    }
}

const QString mountText = QStringLiteral("Mount restic repository");
const QString openText = QStringLiteral("Open mounted repository");
const QString unmountText = QStringLiteral("Unmount restic repository");

bool isWayland()
{
    return QGuiApplication::platformName().startsWith(QLatin1String("wayland"));
}
/// A window handle is passed on Wayland (xdg-foreign) and X11 (window id).
bool hasWindowHandles()
{
    return isWayland() || QGuiApplication::platformName() == QLatin1String("xcb");
}
} // namespace

class PluginTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_tmp;
    QString m_repo;
    QString m_mountedRepo;
    QString m_mountPoint;
    QString m_mountInfo;
    /// m_mountInfo plus a kio-fuse mount holding every test repository.
    QString m_kioFuseMountInfo;
    FakeDaemon m_daemon;
    QThread m_kioFuseThread;
    FakeKioFuse *m_kioFuse = nullptr;
    QWidget m_window;

    static void writeFile(const QString &path, const QByteArray &content)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(content), content.size());
    }

    static void setSkipSlow(bool skip)
    {
        KSharedConfig::Ptr config = KSharedConfig::openConfig(QString::fromLatin1(configFileName));
        if (skip) {
            config->group(QStringLiteral("ContextMenu")).writeEntry("SkipSlowFilesystems", true);
        } else {
            config->group(QStringLiteral("ContextMenu")).deleteEntry("SkipSlowFilesystems");
        }
        config->sync();
    }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        // The KWin and Xvfb runs must really be on Wayland / X11.
        if (const QByteArray wanted = qgetenv("QT_QPA_PLATFORM"); wanted == "wayland" || wanted == "xcb") {
            QCOMPARE(QGuiApplication::platformName(), QString::fromLatin1(wanted));
        }
        m_repo = m_tmp.filePath(QStringLiteral("repo"));
        makeRepo(m_repo);
        m_mountedRepo = m_tmp.filePath(QStringLiteral("mounted"));
        makeRepo(m_mountedRepo);
        // One of our mounts: in the state file and in the (fake) mount table.
        m_mountPoint = mountPointFor(runtimeDirectory(runtimeDirFromEnvironment()), m_mountedRepo);
        QVERIFY(QDir().mkpath(m_mountPoint + QStringLiteral("/snapshots/latest")));
        makeRepo(m_mountPoint + QStringLiteral("/snapshots/latest/backed-up-repo"));
        QVERIFY(writeStateFile(stateFilePath(runtimeDirFromEnvironment()),
                               {MountRecord{.mountPoint = m_mountPoint, .repository = m_mountedRepo, .state = MountState::Mounted}}));
        m_mountInfo = m_tmp.filePath(QStringLiteral("mountinfo"));
        const QByteArray table = "22 1 0:21 / / rw - btrfs /dev/x rw\n99 1 0:99 / " + m_mountPoint.toUtf8() + " ro - fuse restic:1 ro\n";
        writeFile(m_mountInfo, table);
        m_kioFuseMountInfo = m_tmp.filePath(QStringLiteral("mountinfo-kio-fuse"));
        writeFile(m_kioFuseMountInfo, table + "98 1 0:98 / " + m_tmp.path().toUtf8() + " rw - fuse.kio-fuse kio-fuse rw\n");

        QDBusConnection bus = QDBusConnection::sessionBus();
        QVERIFY(bus.registerObject(QStringLiteral("/org/kde/DolphinResticMount"), &m_daemon, QDBusConnection::ExportAllSlots));
        QVERIFY(bus.registerService(QStringLiteral("org.kde.DolphinResticMount")));

        // The network-folder tests use ftp://, whose worker KIO ships
        // (Debian: in kio6, not pulled in by libkf6kio-dev).
        QVERIFY2(isNetworkUrl(QUrl(QStringLiteral("ftp://host/"))), "KIO's ftp worker is not installed");
        m_kioFuse = new FakeKioFuse;
        m_kioFuse->moveToThread(&m_kioFuseThread);
        m_kioFuseThread.start();
        QDBusConnection kioFuseBus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, kioFuseConnection);
        QVERIFY(kioFuseBus.isConnected());
        QVERIFY(kioFuseBus.registerObject(QStringLiteral("/org/kde/KIOFuse"), m_kioFuse, QDBusConnection::ExportAllSlots));
        QVERIFY(kioFuseBus.registerService(QStringLiteral("org.kde.KIOFuse")));

        m_window.resize(300, 200);
        m_window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&m_window));
    }

    void menus()
    {
        ResticMountAction plugin(nullptr, {});
        plugin.setMountInfoPath(m_mountInfo);
        QCOMPARE(texts(plugin.actions(itemsFor({m_repo}), &m_window)), QStringList{mountText});
        QCOMPARE(texts(plugin.actions(itemsFor({m_mountedRepo}), &m_window)), (QStringList{openText, unmountText}));
        QCOMPARE(texts(plugin.actions(itemsFor({m_mountPoint}), &m_window)), QStringList{unmountText});
        // A repository backed up inside a snapshot of our mount: Unmount only.
        QCOMPARE(texts(plugin.actions(itemsFor({m_mountPoint + QStringLiteral("/snapshots/latest/backed-up-repo")}), &m_window)), QStringList{unmountText});
        QVERIFY(plugin.actions(itemsFor({m_tmp.path()}), &m_window).isEmpty()); // not a repo
        QVERIFY(plugin.actions(itemsFor({m_repo, m_mountedRepo}), &m_window).isEmpty()); // two items
        // A file (network folders: networkFolders()).
        const KFileItem file(QUrl::fromLocalFile(m_repo + QStringLiteral("/config")), QStringLiteral("text/plain"), S_IFREG);
        QVERIFY(plugin.actions(KFileItemListProperties({file}), &m_window).isEmpty());
        // No parent widget (Plasma's folder view): the plugin owns the actions.
        const QList<QAction *> owned = plugin.actions(itemsFor({m_repo}), nullptr);
        QCOMPARE(owned.first()->parent(), &plugin);
    }

    void networkFolders()
    {
        ResticMountAction plugin(nullptr, {});
        plugin.setMountInfoPath(m_mountInfo);
        // ftp is a network protocol that KIO itself provides.
        const QString repoUrl = QStringLiteral("ftp://user@host/backups/my%20repo%23");
        const QString mountedUrl = QStringLiteral("ftp://host/mounted");
        m_kioFuse->setPaths({{repoUrl, m_repo}, {mountedUrl, m_mountedRepo}, {QStringLiteral("ftp://host/relative"), QStringLiteral("relative/path")}});
        m_kioFuse->takeCalls();

        QCOMPARE(texts(plugin.actions(remoteItem(repoUrl), &m_window)), QStringList{mountText});
        QCOMPARE(m_kioFuse->takeCalls(), QStringList{repoUrl}); // passed on fully encoded
        QCOMPARE(texts(plugin.actions(remoteItem(mountedUrl), &m_window)), (QStringList{openText, unmountText}));
        // kio-fuse fails, or answers nonsense.
        QVERIFY(plugin.actions(remoteItem(QStringLiteral("ftp://host/unreachable")), &m_window).isEmpty());
        QVERIFY(plugin.actions(remoteItem(QStringLiteral("ftp://host/relative")), &m_window).isEmpty());
        // Not a network protocol: kio-fuse isn't asked.
        m_kioFuse->takeCalls();
        QVERIFY(plugin.actions(remoteItem(QStringLiteral("trash:/repo")), &m_window).isEmpty());
        QVERIFY(m_kioFuse->takeCalls().isEmpty());

        // Mount gets the kio-fuse path, which restic can use.
        m_daemon.calls.clear();
        plugin.actions(remoteItem(repoUrl), &m_window).first()->trigger();
        QVERIFY(QTest::qWaitFor([this] {
            return m_daemon.calls.size() == 1;
        }));
        QCOMPARE(m_daemon.calls[0].path, m_repo);
    }

    void kioFuseTooSlowOrMissing()
    {
        ResticMountAction plugin(nullptr, {});
        plugin.setMountInfoPath(m_mountInfo);
        const QString repoUrl = QStringLiteral("ftp://host/repo");
        m_kioFuse->setPaths({{repoUrl, m_repo}});

        // An unreachable host must not freeze Dolphin for long.
        m_kioFuse->setDelay(std::chrono::milliseconds{1500});
        plugin.setKioFuseTimeout(std::chrono::milliseconds{100});
        QElapsedTimer timer;
        timer.start();
        QVERIFY(plugin.actions(remoteItem(repoUrl), &m_window).isEmpty());
        QCOMPARE_LT(timer.elapsed(), 1000);
        m_kioFuse->setDelay(std::chrono::milliseconds{0});
        plugin.setKioFuseTimeout(kioFuseDefaultTimeout);
        // The late answer is dropped; the next menu works.
        QCOMPARE(texts(plugin.actions(remoteItem(repoUrl), &m_window)), QStringList{mountText});

        // kio-fuse not installed.
        QDBusConnection kioFuseBus(kioFuseConnection);
        QVERIFY(kioFuseBus.unregisterService(QStringLiteral("org.kde.KIOFuse")));
        QVERIFY(plugin.actions(remoteItem(repoUrl), &m_window).isEmpty());
        QVERIFY(kioFuseBus.registerService(QStringLiteral("org.kde.KIOFuse")));
    }

    void networkFoldersWhenSkippingSlowFilesystems()
    {
        const QString repoUrl = QStringLiteral("ftp://host/repo");
        const QString mountedUrl = QStringLiteral("ftp://host/mounted");
        m_kioFuse->setPaths({{repoUrl, m_repo}, {mountedUrl, m_mountedRepo}});
        m_kioFuse->takeCalls();
        setSkipSlow(true);
        const auto restore = qScopeGuard([] {
            setSkipSlow(false);
        });

        // No mounted repository is on kio-fuse: kio-fuse isn't even asked.
        ResticMountAction plugin(nullptr, {});
        plugin.setMountInfoPath(m_mountInfo);
        QVERIFY(plugin.actions(remoteItem(repoUrl), &m_window).isEmpty());
        QVERIFY(plugin.actions(remoteItem(mountedUrl), &m_window).isEmpty());
        QVERIFY(m_kioFuse->takeCalls().isEmpty());

        // A mounted repository on kio-fuse still gets Open and Unmount, but
        // other folders aren't checked for repositories.
        plugin.setMountInfoPath(m_kioFuseMountInfo);
        QCOMPARE(texts(plugin.actions(remoteItem(mountedUrl), &m_window)), (QStringList{openText, unmountText}));
        QVERIFY(plugin.actions(remoteItem(repoUrl), &m_window).isEmpty());
        QCOMPARE(m_kioFuse->takeCalls(), (QStringList{mountedUrl, repoUrl}));
    }

    void staleStateFileIsIgnored()
    {
        // The real mount table doesn't have our fake mount: no Unmount.
        ResticMountAction plugin(nullptr, {});
        QVERIFY(plugin.actions(itemsFor({m_mountPoint}), &m_window).isEmpty());
        QCOMPARE(texts(plugin.actions(itemsFor({m_mountedRepo}), &m_window)), QStringList{mountText});
    }

    void skipSlowSetting()
    {
        QVERIFY(!skipSlowFilesystemsSetting());
        setSkipSlow(true);
        QVERIFY(skipSlowFilesystemsSetting());
        setSkipSlow(false);
    }

    void mountAndUnmountCallTheDaemon()
    {
        ResticMountAction plugin(nullptr, {});
        plugin.setMountInfoPath(m_mountInfo);
        m_daemon.calls.clear();
        plugin.actions(itemsFor({m_repo}), &m_window).first()->trigger();
        QVERIFY(QTest::qWaitFor([this] {
            return m_daemon.calls.size() == 1;
        }));
        QCOMPARE(m_daemon.calls[0].method, QStringLiteral("Mount"));
        QCOMPARE(m_daemon.calls[0].path, m_repo);
        // On Wayland the window is exported (xdg-foreign) for the daemon's dialogs.
        QCOMPARE(!m_daemon.calls[0].handle.isEmpty(), hasWindowHandles());

        plugin.actions(itemsFor({m_mountPoint}), &m_window).first()->trigger();
        QVERIFY(QTest::qWaitFor([this] {
            return m_daemon.calls.size() == 2;
        }));
        QCOMPARE(m_daemon.calls[1].method, QStringLiteral("Unmount"));
        QCOMPARE(m_daemon.calls[1].path, m_mountPoint);

        // The daemon's own errors are not shown again by the plugin.
        m_daemon.fail = true;
        plugin.actions(itemsFor({m_repo}), &m_window).first()->trigger();
        QVERIFY(QTest::qWaitFor([this] {
            return m_daemon.calls.size() == 3;
        }));
        QTest::qWait(200);
        QVERIFY(!m_window.findChild<QMessageBox *>(QStringLiteral("daemonUnreachable")));
        m_daemon.fail = false;
    }

    void pluginGoneBeforeTheWindowIsExported()
    {
        auto plugin = std::make_unique<ResticMountAction>(nullptr, QVariantList{});
        m_daemon.calls.clear();
        plugin->actions(itemsFor({m_repo}), &m_window).first()->trigger();
        plugin.reset(); // on Wayland the export is still pending: nothing is sent
        QTest::qWait(500);
        QCOMPARE(m_daemon.calls.size(), isWayland() ? 0u : 1u);
    }

    void openMounted()
    {
        const QString marker = m_tmp.filePath(QStringLiteral("opened"));
        QVERIFY(installFakeFileManager(marker));

        ResticMountAction plugin(nullptr, {});
        plugin.setMountInfoPath(m_mountInfo);
        plugin.actions(itemsFor({m_mountedRepo}), &m_window).first()->trigger();
        QVERIFY(QTest::qWaitFor(
            [&marker] {
                return QFile::exists(marker);
            },
            20000));
    }

    void daemonUnreachable()
    {
        QDBusConnection::sessionBus().unregisterService(QStringLiteral("org.kde.DolphinResticMount"));
        ResticMountAction plugin(nullptr, {});
        plugin.actions(itemsFor({m_repo}), &m_window).first()->trigger();
        QMessageBox *box = nullptr;
        QVERIFY(QTest::qWaitFor([this, &box] {
            box = m_window.findChild<QMessageBox *>(QStringLiteral("daemonUnreachable"));
            return box != nullptr;
        }));
        box->close();
        QVERIFY(QDBusConnection::sessionBus().registerService(QStringLiteral("org.kde.DolphinResticMount")));
    }

    void parentWindowRequest()
    {
        std::optional<ParentWindowInfo> info;
        const auto store = [&info](const ParentWindowInfo &i) {
            info = i;
        };
        ParentWindowRequest::start(nullptr, store);
        QVERIFY(info && info->handle.isEmpty());
        info.reset();
        QWidget hidden; // never shown: no native window
        ParentWindowRequest::start(&hidden, store);
        QVERIFY(info && info->handle.isEmpty());
        info.reset();
        // A timeout of zero: whatever arrived first (on Wayland: nothing yet).
        ParentWindowRequest::start(&m_window, store, std::chrono::milliseconds{0});
        QVERIFY(QTest::qWaitFor([&info] {
            return info.has_value();
        }));
        QTest::qWait(300); // late results after the timeout are ignored
        info.reset();
        ParentWindowRequest::start(&m_window, store);
        QVERIFY(QTest::qWaitFor([&info] {
            return info.has_value();
        }));
        QCOMPARE(!info->handle.isEmpty(), hasWindowHandles());
    }

    void loadAndUnload()
    {
        // The factory is created on load and deleted on unload.
        QPluginLoader loader(QStringLiteral(PLUGIN_FILE));
        QVERIFY2(loader.load(), qPrintable(loader.errorString()));
        QVERIFY(qobject_cast<KPluginFactory *>(loader.instance()));
        QVERIFY(loader.unload());
    }

    void cleanupTestCase()
    {
        QDBusConnection::disconnectFromBus(kioFuseConnection);
        m_kioFuseThread.quit();
        m_kioFuseThread.wait();
        delete m_kioFuse;
    }

    void metadataAndFactory()
    {
        const KPluginMetaData md(QStringLiteral(PLUGIN_FILE));
        QVERIFY(md.isValid());
        QCOMPARE(md.name(), QStringLiteral("Mount restic Repositories"));
        QCOMPARE(md.mimeTypes(), QStringList{QStringLiteral("inode/directory")});
        const auto result = KPluginFactory::instantiatePlugin<KAbstractFileItemActionPlugin>(md);
        QVERIFY2(result, qPrintable(result.errorString));
        delete result.plugin;
    }
};

QTEST_MAIN(PluginTest)
#include "plugin_test.moc"
