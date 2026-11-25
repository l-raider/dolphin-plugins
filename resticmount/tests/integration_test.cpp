// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

// Real restic + FUSE: MountManager with the real mount table, fusermount3,
// /proc scan and restic, against the repositories built by
// tools/restic-test-setup.sh (in $RESTICMOUNT_TEST_DIR). The plugin's menu
// is checked against the real mounts too. Exit code 77 (skipped) without
// restic, fusermount3, /dev/fuse or the fixtures.

#include "daemonfixture.h"
#include "procmounttable.h"
#include "resticmountaction.h"

#include <KFileItem>

#include <QAction>
#include <QApplication>
#include <QDirIterator>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>

#include <csignal>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace resticmount;
using namespace resticmount::test;

namespace
{
QString fixtures()
{
    return qEnvironmentVariable("RESTICMOUNT_TEST_DIR");
}
QString repoPath(const QString &name)
{
    return fixtures() + QStringLiteral("/repos/") + name;
}
QString passwordOf(const QString &name)
{
    QFile f(fixtures() + QStringLiteral("/passwords/") + name + QStringLiteral(".txt"));
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}
bool built(const QString &name)
{
    return QFileInfo::exists(repoPath(name) + QStringLiteral("/config")) || QFileInfo(repoPath(name)).exists();
}

/// MountManager with the real system services.
class RealFixture
{
public:
    QTemporaryDir tmp;
    QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    ProcMountTable table;
    FakePasswordStore store;
    FakeUi ui;
    FakeNotifier notifier;
    FakeOpener opener;
    FuseUnmounter unmounter;
    RawSettings raw;
    /// Added to the real clock, to move idle time forward.
    std::chrono::steady_clock::duration skew{};
    std::unique_ptr<MountManager> manager;

    RealFixture()
    {
        raw.openAfterMount = false;
        manager = std::make_unique<MountManager>(ManagerServices{
            .mountTable = table,
            .passwords = store,
            .ui = ui,
            .notifier = notifier,
            .opener = opener,
            .unmounter = unmounter,
            .loadSettings =
                [this] {
                    return validateSettings(raw, runtime);
                },
            .saveResticExecutable = [](const QString &) { },
            .checkBinary =
                [](const QString &configured) {
                    return checkResticBinary(configured);
                },
            .processesUsing =
                [](const QString &dir, std::span<const pid_t> ignore, std::optional<quint64> watchedDevice) {
                    return processesUsing(dir, ignore, QStringLiteral("/proc"), watchedDevice);
                },
            .runtimeDir = runtime,
            .clock =
                [this] {
                    return std::chrono::steady_clock::now() + skew;
                },
        });
    }
    ~RealFixture()
    {
        // Never leave mounts behind.
        if (!manager->isIdle()) {
            QSignalSpy done(manager.get(), &MountManager::shutdownFinished);
            manager->shutdown();
            (void)done.wait(30000);
        }
    }
    RealFixture(const RealFixture &) = delete;
    RealFixture &operator=(const RealFixture &) = delete;

    using Result = std::expected<QString, RequestError>;
    Result mount(const QString &repo)
    {
        std::optional<Result> result;
        manager->mount(repo, {}, [&result](Result r) {
            result = std::move(r);
        });
        if (!QTest::qWaitFor(
                [&result] {
                    return result.has_value();
                },
                60000)) {
            return std::unexpected(RequestError::ShuttingDown);
        }
        return *result;
    }
    Result unmount(const QString &mountPoint)
    {
        std::optional<Result> result;
        manager->unmount(mountPoint, {}, [&result](Result r) {
            result = std::move(r);
        });
        if (!QTest::qWaitFor(
                [&result] {
                    return result.has_value();
                },
                60000)) {
            return std::unexpected(RequestError::ShuttingDown);
        }
        return *result;
    }
    [[nodiscard]] bool isMounted(const QString &mountPoint) const
    {
        const auto entry = findMount(readMountInfo(), mountPoint);
        return entry && isFuse(*entry);
    }
};

/// The first regular file in the latest snapshot of a mount.
QString someFile(const QString &mountPoint)
{
    QDirIterator it(mountPoint + QStringLiteral("/snapshots/latest"), QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
    return it.hasNext() ? it.next() : QString();
}

QStringList menuFor(ResticMountAction &plugin, const QString &path)
{
    QStringList texts;
    const KFileItemList items{KFileItem(QUrl::fromLocalFile(path), QStringLiteral("inode/directory"), S_IFDIR)};
    for (const QAction *a : plugin.actions(KFileItemListProperties(items), nullptr)) {
        texts << a->text();
    }
    return texts;
}
} // namespace

class IntegrationTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    void mountReadUnmountWithoutPassword()
    {
        RealFixture f;
        const auto mp = f.mount(repoPath(QStringLiteral("nopw")));
        QVERIFY2(mp, qPrintable(f.notifier.events.empty() ? QString() : f.notifier.events.back().details));
        QVERIFY(f.isMounted(*mp));
        QVERIFY(f.ui.passwordRequests.empty());
        QVERIFY(!QDir(*mp + QStringLiteral("/snapshots")).entryList(QDir::NoDotAndDotDot | QDir::AllEntries).isEmpty());
        const QString file = someFile(*mp);
        QVERIFY(!file.isEmpty());
        QFile content(file);
        QVERIFY(content.open(QIODevice::ReadOnly));
        content.read(16);
        content.close();

        // The plugin sees the real mount (state file + /proc/self/mountinfo).
        ResticMountAction plugin(nullptr, {});
        QCOMPARE(menuFor(plugin, repoPath(QStringLiteral("nopw"))),
                 (QStringList{QStringLiteral("Open mounted repository"), QStringLiteral("Unmount restic repository")}));
        QCOMPARE(menuFor(plugin, *mp), QStringList{QStringLiteral("Unmount restic repository")});
        QCOMPARE(menuFor(plugin, *mp + QStringLiteral("/snapshots")), QStringList{QStringLiteral("Unmount restic repository")});

        QVERIFY(f.unmount(*mp));
        QVERIFY(!f.isMounted(*mp));
        QVERIFY(!QFileInfo::exists(*mp));
        QCOMPARE(menuFor(plugin, repoPath(QStringLiteral("nopw"))), QStringList{QStringLiteral("Mount restic repository")});
    }

    void baseDirectoryThroughASymlink()
    {
        // The kernel records the mount under the resolved path (review
        // finding 1: the mount hung in Mounting and left a dead mount).
        RealFixture f;
        QVERIFY(QDir().mkpath(f.tmp.filePath(QStringLiteral("real"))));
        QVERIFY(QFile::link(f.tmp.filePath(QStringLiteral("real")), f.tmp.filePath(QStringLiteral("link"))));
        f.raw.baseDirectory = f.tmp.filePath(QStringLiteral("link/mounts"));
        const auto mp = f.mount(repoPath(QStringLiteral("nopw")));
        QVERIFY(mp);
        QVERIFY(mp->startsWith(f.tmp.filePath(QStringLiteral("real/mounts/"))));
        QVERIFY(f.isMounted(*mp));
        QVERIFY(f.unmount(*mp));
        QVERIFY(!f.isMounted(*mp));
    }

    void passwordRepositories_data()
    {
        QTest::addColumn<QString>("name");
        for (const char *name : {"pw-v1", "pw-v2-nocompress", "pw-v2-maxcompress", "pw-v2-default", "pack-min", "history", "tz-offset", "empty"}) {
            QTest::newRow(name) << QString::fromLatin1(name);
        }
    }
    void passwordRepositories()
    {
        QFETCH(QString, name);
        if (!built(name)) {
            QSKIP("scenario not built");
        }
        RealFixture f;
        f.ui.passwordAnswers = {passwordOf(name)};
        const auto mp = f.mount(repoPath(name));
        QVERIFY2(mp, qPrintable(f.notifier.events.empty() ? QString() : f.notifier.events.back().details));
        QCOMPARE(f.ui.passwordRequests.size(), 1u); // after the empty-password probe
        QVERIFY(f.unmount(*mp));
    }

    void multikey()
    {
        RealFixture f;
        // Password 2's key was removed; passwords 1 and 3 work.
        f.ui.passwordAnswers = {passwordOf(QStringLiteral("multikey-2")), passwordOf(QStringLiteral("multikey-3"))};
        const auto mp = f.mount(repoPath(QStringLiteral("multikey")));
        QVERIFY(mp);
        QCOMPARE(f.ui.passwordRequests.size(), 2u);
        QVERIFY(!f.ui.passwordRequests[1].message.isEmpty());
        QVERIFY(f.unmount(*mp));
    }

    void wrongPassword()
    {
        RealFixture f;
        f.ui.passwordAnswers = {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")};
        QCOMPARE(f.mount(repoPath(QStringLiteral("pw-v1"))).error(), RequestError::WrongPassword);
        QVERIFY(f.notifier.has(QStringLiteral("wrongPassword")));
        QVERIFY(f.manager->mounts().empty());
    }

    void notRepositories()
    {
        RealFixture f;
        QCOMPARE(f.mount(fixtures() + QStringLiteral("/src")).error(), RequestError::NotARepository);
        for (const char *name : {"noaccess", "noaccess-root"}) {
            if (built(QString::fromLatin1(name))) {
                QCOMPARE(f.mount(repoPath(QString::fromLatin1(name))).error(), RequestError::NotARepository);
            }
        }
        // Decoys look like repositories at a glance but aren't.
        ResticMountAction plugin(nullptr, {});
        const QDir decoys(fixtures() + QStringLiteral("/decoys"));
        for (const QString &entry : decoys.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            QVERIFY2(menuFor(plugin, decoys.filePath(entry)).isEmpty(), qPrintable(entry));
        }
    }

    void lockedRepositories_data()
    {
        QTest::addColumn<QString>("name");
        QTest::newRow("read-only") << QStringLiteral("readonly");
        QTest::newRow("stale lock") << QStringLiteral("stale-lock");
    }
    void lockedRepositories()
    {
        QFETCH(QString, name);
        RealFixture f;
        f.ui.passwordAnswers = {passwordOf(name), passwordOf(name)};
        QCOMPARE(f.mount(repoPath(name)).error(), RequestError::ResticFailed);
        QVERIFY(f.notifier.has(QStringLiteral("locked")));
        // "Mount without lock" from the notification.
        f.notifier.lockAction();
        QVERIFY(QTest::qWaitFor(
            [&f] {
                return !f.manager->mounts().empty() && f.manager->mounts()[0].state == MountState::Mounted;
            },
            60000));
        QVERIFY(f.unmount(f.manager->mounts()[0].mountPoint));
    }

    void damagedRepositories_data()
    {
        QTest::addColumn<QString>("name");
        QTest::newRow("corrupt-data") << QStringLiteral("corrupt-data");
        QTest::newRow("corrupt-tree") << QStringLiteral("corrupt-tree");
        QTest::newRow("missing-pack") << QStringLiteral("missing-pack");
    }
    void damagedRepositories()
    {
        // restic mounts them; reading damaged files fails, but the mount and
        // unmount work.
        QFETCH(QString, name);
        RealFixture f;
        f.ui.passwordAnswers = {passwordOf(name)};
        const auto mp = f.mount(repoPath(name));
        QVERIFY(mp);
        QVERIFY(f.unmount(*mp));
    }

    void nestedRepositoryInsideAMount()
    {
        RealFixture f;
        f.ui.passwordAnswers = {passwordOf(QStringLiteral("nested"))};
        const auto mp = f.mount(repoPath(QStringLiteral("nested")));
        QVERIFY(mp);
        // The snapshot contains a copy of nopw: not mountable from inside.
        QDirIterator it(*mp + QStringLiteral("/snapshots/latest"), {QStringLiteral("nopw-copy")}, QDir::Dirs, QDirIterator::Subdirectories);
        QVERIFY(it.hasNext());
        const QString inner = it.next();
        QCOMPARE(f.mount(inner).error(), RequestError::InsideMount);
        ResticMountAction plugin(nullptr, {});
        QCOMPARE(menuFor(plugin, inner), QStringList{QStringLiteral("Unmount restic repository")});
        QVERIFY(f.unmount(*mp));
    }

    void busyUnmount()
    {
        RealFixture f;
        const auto mp = f.mount(repoPath(QStringLiteral("nopw")));
        QVERIFY(mp);
        const QString file = someFile(*mp);
        const int fd = ::open(QFile::encodeName(file).constData(), O_RDONLY | O_CLOEXEC);
        QVERIFY(fd >= 0);
        // Busy: we hold a file open. Cancel first, then unmount anyway.
        f.ui.busyAnswers = {false, true};
        QCOMPARE(f.unmount(*mp).error(), RequestError::Canceled);
        QCOMPARE(f.ui.busyRequests.back().front().pid, ::getpid());
        QVERIFY(f.isMounted(*mp));
        QVERIFY(f.unmount(*mp));
        QVERIFY(!f.isMounted(*mp)); // detached even though the file is still open
        ::close(fd);
        QVERIFY(QTest::qWaitFor([&mp] {
            return !QFileInfo::exists(*mp) || QDir(*mp).isEmpty();
        }));
    }

    void newSnapshotsShowWhileMounted()
    {
        RealFixture f;
        const auto mp = f.mount(repoPath(QStringLiteral("live-nopw")));
        QVERIFY(mp);
        const auto count = [&mp] {
            return QDir(*mp + QStringLiteral("/ids")).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size();
        };
        const auto before = count();
        QProcess mutate;
        mutate.start(QStringLiteral(SETUP_SCRIPT), {QStringLiteral("mutate"), QStringLiteral("live-nopw"), QStringLiteral("add-snapshot")});
        QVERIFY(mutate.waitForFinished(120000));
        QCOMPARE(mutate.exitCode(), 0);
        // restic reloads the snapshot list at most about once a minute
        // (measured with 0.19.1: the new one appeared after 45-60 s).
        QVERIFY(QTest::qWaitFor(
            [&count, before] {
                return count() > before;
            },
            90000));
        QVERIFY(f.unmount(*mp));
    }

    void dolphinViewingKeepsTheMount()
    {
        // The reported bug, with the real Dolphin: a window showing a folder
        // deep inside the mount (an inotify watch, no open file) must keep it
        // mounted; once Dolphin is gone, the mount is idle.
        const QString dolphin = QStandardPaths::findExecutable(QStringLiteral("dolphin"));
        if (dolphin.isEmpty()) {
            QSKIP("dolphin is not installed");
        }
        RealFixture f;
        f.raw.idleTimeoutMinutes = 1;
        const auto mp = f.mount(repoPath(QStringLiteral("nopw")));
        QVERIFY(mp);
        // A folder a few levels deep (the iterator is closed again: an open
        // directory in the mount would itself count as using it).
        const QString deep = [&mp] {
            QDirIterator dirs(*mp + QStringLiteral("/snapshots/latest"), QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
            QString found;
            for (int i = 0; i < 4 && dirs.hasNext(); ++i) {
                found = dirs.next();
            }
            return found;
        }();
        QVERIFY(!deep.isEmpty());

        QProcess viewer;
        viewer.start(dolphin, {QStringLiteral("--new-window"), deep});
        QVERIFY(viewer.waitForStarted());
        const quint64 device = findMount(readMountInfo(), *mp)->device;
        QVERIFY(QTest::qWaitFor(
            [&] {
                const auto users = processesUsing(*mp, {}, QStringLiteral("/proc"), device);
                return std::ranges::any_of(users, [&viewer](const ProcessUse &u) {
                    return u.pid == static_cast<pid_t>(viewer.processId());
                });
            },
            20000));
        f.skew += std::chrono::hours{1};
        f.manager->checkIdle();
        QVERIFY(!f.notifier.has(QStringLiteral("idleWarning")));
        QCOMPARE(f.manager->mounts().at(0).state, MountState::Mounted);

        viewer.kill();
        viewer.waitForFinished();
        f.skew += std::chrono::minutes{2};
        f.manager->checkIdle();
        const bool gone = QTest::qWaitFor(
            [&f] {
                return f.manager->mounts().empty();
            },
            30000);
        QVERIFY(gone);
        QVERIFY(!f.isMounted(*mp));
    }

    void manySnapshots()
    {
        if (!built(QStringLiteral("many-snapshots"))) {
            QSKIP("many-snapshots is only built without --quick");
        }
        RealFixture f;
        const auto mp = f.mount(repoPath(QStringLiteral("many-snapshots")));
        QVERIFY(mp);
        QVERIFY(f.unmount(*mp));
    }

    void shutdownUnmountsRealMounts()
    {
        RealFixture f;
        f.ui.passwordAnswers = {passwordOf(QStringLiteral("pw-v1"))};
        const auto a = f.mount(repoPath(QStringLiteral("nopw")));
        const auto b = f.mount(repoPath(QStringLiteral("pw-v1")));
        QVERIFY(a && b);
        QSignalSpy done(f.manager.get(), &MountManager::shutdownFinished);
        f.manager->shutdown();
        QVERIFY(done.wait(30000));
        QVERIFY(!f.isMounted(*a));
        QVERIFY(!f.isMounted(*b));
    }

    void usersOwnMountSurvivesStartup()
    {
        // A `restic mount` the user made below the base folder is left alone
        // when the daemon starts (README: "left alone"; review finding 3).
        RealFixture f;
        const QString base = runtimeDirectory(f.runtime);
        const QString mine = base + QStringLiteral("/mine");
        QVERIFY(QDir().mkpath(mine));
        QProcess restic;
        restic.start(QStringLiteral("restic"),
                     {QStringLiteral("--repo=local:") + repoPath(QStringLiteral("nopw")),
                      QStringLiteral("--insecure-no-password"),
                      QStringLiteral("mount"),
                      QStringLiteral("--"),
                      mine});
        QVERIFY(QTest::qWaitFor(
            [&f, &mine] {
                return f.isMounted(mine);
            },
            30000));
        f.manager->cleanupLeftovers();
        QTest::qWait(500);
        QVERIFY(f.isMounted(mine));
        QCOMPARE(restic.state(), QProcess::Running);
        ::kill(static_cast<pid_t>(restic.processId()), SIGINT);
        QVERIFY(restic.waitForFinished(30000));
        QVERIFY(!f.isMounted(mine));
    }

    void leftoversFromACrashedDaemon()
    {
        // A daemon that died: restic killed, the dead mount left behind. On a
        // private copy: the killed restic leaves a (stale) lock behind.
        QTemporaryDir copyDir;
        const QString copy = copyDir.filePath(QStringLiteral("nopw"));
        QCOMPARE(QProcess::execute(QStringLiteral("cp"), {QStringLiteral("-a"), repoPath(QStringLiteral("nopw")), copy}), 0);
        QString mountPoint;
        {
            RealFixture f;
            const auto mp = f.mount(copy);
            QVERIFY(mp);
            mountPoint = *mp;
            QProcess::execute(QStringLiteral("pkill"), {QStringLiteral("-KILL"), QStringLiteral("-f"), QStringLiteral("^\\S*restic .*mount -- ") + mountPoint});
            QVERIFY(QTest::qWaitFor([&f] {
                return f.notifier.has(QStringLiteral("unexpectedUnmount"));
            }));
            QVERIFY(!f.isMounted(mountPoint)); // the daemon cleaned up its dead mount
        }
        // A new daemon also cleans up what an old state file lists.
        QDir().mkpath(mountPoint);
        QVERIFY(writeStateFile(stateFilePath(qEnvironmentVariable("XDG_RUNTIME_DIR")),
                               {MountRecord{.mountPoint = mountPoint, .repository = copy, .state = MountState::Mounted}}));
        RealFixture g;
        g.manager->cleanupLeftovers();
        QVERIFY(!QFileInfo::exists(mountPoint));
        QVERIFY(readStateFile(stateFilePath(qEnvironmentVariable("XDG_RUNTIME_DIR"))).empty());
    }
};

int main(int argc, char **argv)
{
    const bool haveRestic = !QStandardPaths::findExecutable(QStringLiteral("restic")).isEmpty();
    const bool haveFuse = ::access("/dev/fuse", R_OK | W_OK) == 0 && !QStandardPaths::findExecutable(QStringLiteral("fusermount3")).isEmpty();
    const bool haveFixtures = QFileInfo::exists(fixtures() + QStringLiteral("/repos/nopw/config"));
    if (!haveRestic || !haveFuse || !haveFixtures) {
        fprintf(stderr, "skipping: restic=%d fuse=%d fixtures=%d (RESTICMOUNT_TEST_DIR=%s)\n", haveRestic, haveFuse, haveFixtures, qPrintable(fixtures()));
        return 77;
    }
    QApplication app(argc, argv);
    IntegrationTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "integration_test.moc"
