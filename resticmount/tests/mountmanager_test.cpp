// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "daemonfixture.h"

#include <QElapsedTimer>
#include <QProcess>
#include <QSignalSpy>

using namespace resticmount;
using namespace resticmount::test;
using namespace std::chrono_literals;
using SK = StoredSecret::Kind;

namespace
{
bool waitFor(const std::function<bool()> &predicate, int ms = 10000)
{
    return QTest::qWaitFor(predicate, ms);
}
} // namespace

class MountManagerTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void mountWithoutPassword()
    {
        Fixture f;
        f.create();
        const QString repo = f.makeRepo(QStringLiteral("nopw"));
        const auto result = f.mount(repo, ParentWindow{.handle = QStringLiteral("h"), .activationToken = QStringLiteral("tok")});
        QVERIFY(result);
        QCOMPARE(*result, mountPointFor(runtimeDirectory(f.runtime), repo));
        QVERIFY(f.isMountedInTable(*result));
        // State file, opener, notifications, remembered marker.
        QCOMPARE(f.stateFile().size(), 1u);
        QCOMPARE(f.stateFile()[0].state, MountState::Mounted);
        QCOMPARE(f.opener.opened, QStringList{*result});
        QCOMPARE(f.opener.tokens, QStringList{QStringLiteral("tok")});
        QVERIFY(f.notifier.has(QStringLiteral("mounting")));
        QCOMPARE(f.notifier.closed.size(), 1u);
        QVERIFY(f.ui.passwordRequests.empty());
        QCOMPARE(f.store.lookup(walletKey(f.control(QStringLiteral("../repos/nopw/config")))).kind, SK::NoPassword);
        QVERIFY(f.control(QStringLiteral("calls")).contains("--insecure-no-password"));
        // The mount point is private.
        QCOMPARE(QFileInfo(*result).permissions() & (QFileDevice::ReadOther | QFileDevice::ReadGroup), QFileDevice::Permissions{});
    }

    void mountWithPasswordDialogAndRemember()
    {
        Fixture f;
        f.create();
        f.setControl(QStringLiteral("password"), "s3cret pass");
        f.ui.passwordAnswers = {QStringLiteral("s3cret pass")};
        f.ui.remember = true;
        const QString repo = f.makeRepo(QStringLiteral("pw"));
        const auto result = f.mount(repo);
        QVERIFY(result);
        QCOMPARE(f.ui.passwordRequests.size(), 1u);
        QCOMPARE(f.ui.passwordRequests[0].repository, repo);
        QVERIFY(f.ui.passwordRequests[0].offerRemember);
        QVERIFY(f.ui.passwordRequests[0].message.isEmpty());
        QCOMPARE(f.control(QStringLiteral("stdin")), QByteArray("s3cret pass"));
        const auto key = walletKey(f.control(QStringLiteral("../repos/pw/config")));
        QCOMPARE(f.store.lookup(key).kind, SK::Password);
        QCOMPARE(f.store.lookup(key).password, QStringLiteral("s3cret pass"));
        QCOMPARE(f.store.lookup(key).repository, repo);
        // The password never appears in restic's arguments.
        QVERIFY(!f.control(QStringLiteral("calls")).contains("s3cret"));

        // Next time the remembered password is used without a dialog.
        QVERIFY(f.unmount(*result));
        const auto again = f.mount(repo);
        QVERIFY2(
            again,
            qPrintable(QStringLiteral("error %1, calls:\n%2\nstdin: %3\nevents: %4")
                           .arg(static_cast<int>(again ? -1 : static_cast<int>(again.error())))
                           .arg(QString::fromUtf8(f.control(QStringLiteral("calls"))), QString::fromUtf8(f.control(QStringLiteral("stdin"))))
                           .arg(f.notifier.events.empty() ? QString() : f.notifier.events.back().kind + QLatin1Char(' ') + f.notifier.events.back().details)));
        QCOMPARE(f.ui.passwordRequests.size(), 1u);
    }

    void environmentIsFiltered()
    {
        Fixture f;
        qputenv("RESTIC_PASSWORD", "leak");
        qputenv("RESTIC_HOST", "other");
        qputenv("RESTIC_CACHE_DIR", "/tmp/cache");
        f.create();
        QVERIFY(f.mount(f.makeRepo(QStringLiteral("env"))));
        qunsetenv("RESTIC_PASSWORD");
        qunsetenv("RESTIC_HOST");
        qunsetenv("RESTIC_CACHE_DIR");
        QCOMPARE(f.control(QStringLiteral("env")), QByteArray("RESTIC_CACHE_DIR=/tmp/cache\n"));
    }

    void wrongPasswordThreeTimes()
    {
        Fixture f;
        f.create();
        f.setControl(QStringLiteral("password"), "right");
        f.ui.passwordAnswers = {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")};
        const QString repo = f.makeRepo(QStringLiteral("wrong"));
        const auto result = f.mount(repo);
        QCOMPARE(result.error(), RequestError::WrongPassword);
        QCOMPARE(f.ui.passwordRequests.size(), 3u);
        QVERIFY(!f.ui.passwordRequests[1].message.isEmpty());
        QVERIFY(f.notifier.has(QStringLiteral("wrongPassword")));
        QVERIFY(f.manager->mounts().empty());
        QVERIFY(!QFileInfo::exists(mountPointFor(runtimeDirectory(f.runtime), repo)));
        QVERIFY(f.stateFile().empty());
    }

    void cancelDialog()
    {
        Fixture f;
        f.create();
        f.setControl(QStringLiteral("password"), "x");
        f.ui.passwordAnswers = {std::nullopt};
        QCOMPARE(f.mount(f.makeRepo(QStringLiteral("cancel"))).error(), RequestError::Canceled);
        QVERIFY(!f.notifier.has(QStringLiteral("wrongPassword")));
    }

    void refusedRequests()
    {
        Fixture f;
        f.create();
        QCOMPARE(f.mount(f.tmp.filePath(QStringLiteral("missing"))).error(), RequestError::NotARepository);
        QVERIFY(f.notifier.has(QStringLiteral("resticError")));
        QCOMPARE(f.mount(f.repos).error(), RequestError::NotARepository);

        // Duplicate while the password dialog is open, then already mounted.
        f.setControl(QStringLiteral("password"), "pw");
        const QString repo = f.makeRepo(QStringLiteral("dup"));
        auto first = f.startMount(repo);
        QVERIFY(waitFor([&] {
            return static_cast<bool>(f.ui.pendingPassword);
        }));
        QCOMPARE(f.mount(repo).error(), RequestError::AlreadyInProgress);
        std::exchange(f.ui.pendingPassword, {})(QStringLiteral("pw"), false);
        QVERIFY(waitFor([&] {
            return first->has_value();
        }));
        QVERIFY(**first);
        QCOMPARE(f.mount(repo).error(), RequestError::AlreadyMounted);
        // Only one restic was started for the repository.
        QCOMPARE(f.control(QStringLiteral("calls")).count('\n'), 2); // empty probe + dialog

        // A repository inside our mount.
        const QString inside = first->value().value() + QStringLiteral("/snapshots/latest/repo");
        QDir().mkpath(inside);
        QDir d;
        d.mkpath(inside + QStringLiteral("/keys"));
        d.mkpath(inside + QStringLiteral("/snapshots"));
        d.mkpath(inside + QStringLiteral("/data"));
        QFile c(inside + QStringLiteral("/config"));
        QVERIFY(c.open(QIODevice::WriteOnly));
        c.write(QByteArray(50, 'x'));
        c.close();
        QFile k(inside + QStringLiteral("/keys/") + QString(64, QLatin1Char('b')));
        QVERIFY(k.open(QIODevice::WriteOnly));
        k.close();
        QCOMPARE(f.mount(inside).error(), RequestError::InsideMount);
    }

    void baseDirectoryThroughASymlink()
    {
        // ~/mnt as a symlink, or /home as one (Fedora Atomic): the kernel
        // records the mount under the resolved path. Before the fix the
        // mount never "appeared" and the request hung in Mounting.
        Fixture f;
        QVERIFY(QDir().mkpath(f.tmp.filePath(QStringLiteral("real"))));
        QVERIFY(QFile::link(f.tmp.filePath(QStringLiteral("real")), f.tmp.filePath(QStringLiteral("link"))));
        f.raw.baseDirectory = f.tmp.filePath(QStringLiteral("link/mnt"));
        f.create();
        const QString repo = f.makeRepo(QStringLiteral("viasymlink"));
        const auto mp = f.mount(repo);
        QVERIFY(mp);
        QCOMPARE(*mp, mountPointFor(f.tmp.filePath(QStringLiteral("real/mnt")), repo));
        QVERIFY(f.isMountedInTable(*mp));
        QCOMPARE(f.stateFile().at(0).mountPoint, *mp);
        QVERIFY(f.unmount(*mp));
        QVERIFY(!f.isMountedInTable(*mp));
    }

    void noBaseDirectory()
    {
        Fixture f;
        f.runtime.clear();
        f.create();
        QCOMPARE(f.mount(f.makeRepo(QStringLiteral("r"))).error(), RequestError::NoBaseDirectory);
    }

    void mountPointCantBeCreated()
    {
        Fixture f;
        QFile file(f.tmp.filePath(QStringLiteral("afile")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        f.raw.baseDirectory = file.fileName() + QStringLiteral("/sub");
        f.create();
        QCOMPARE(f.mount(f.makeRepo(QStringLiteral("r"))).error(), RequestError::MountPointFailed);
        QVERIFY(f.notifier.has(QStringLiteral("resticError")));
        // The mount point itself can't be created (its name is taken by a file).
        Fixture g;
        g.create();
        const QString repo = g.makeRepo(QStringLiteral("taken"));
        const QString mp = mountPointFor(runtimeDirectory(g.runtime), repo);
        QVERIFY(QDir().mkpath(runtimeDirectory(g.runtime)));
        QFile blocker(mp);
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        QCOMPARE(g.mount(repo).error(), RequestError::MountPointFailed);
    }

    void resticBinaryDialog()
    {
        Fixture f;
        f.raw.resticExecutable = f.tmp.filePath(QStringLiteral("no-such-restic"));
        f.create();
        // Cancel: the mount is aborted, nothing saved.
        f.ui.binaryAnswers = {std::nullopt};
        const QString repo = f.makeRepo(QStringLiteral("bin"));
        QCOMPARE(f.mount(repo).error(), RequestError::ResticUnusable);
        QCOMPARE(f.ui.binaryErrors.size(), 1u);
        QCOMPARE(f.ui.binaryErrors[0].problem, BinaryProblem::Missing);
        QVERIFY(f.savedResticPaths.isEmpty());
        // Browse to the (fake) restic: saved, mount continues.
        f.ui.binaryAnswers = {fakeRestic};
        QVERIFY(f.mount(repo));
        QCOMPARE(f.savedResticPaths, QStringList{fakeRestic});
    }

    void lockedThenMountWithoutLock()
    {
        Fixture f;
        f.create();
        f.setControl(QStringLiteral("mode"), "locked");
        const QString repo = f.makeRepo(QStringLiteral("locked"));
        QCOMPARE(f.mount(repo).error(), RequestError::ResticFailed);
        QVERIFY(f.notifier.has(QStringLiteral("locked")));
        QVERIFY(f.notifier.events.back().details.contains(QStringLiteral("already locked")));
        // Nothing is mounted, but the daemon must stay for the button.
        QVERIFY(f.manager->mounts().empty());
        QVERIFY(!f.manager->isIdle());
        // "Mount without lock" from the notification.
        f.notifier.lockAction();
        QVERIFY(waitFor([&] {
            return !f.manager->mounts().empty() && f.manager->mounts()[0].state == MountState::Mounted;
        }));
        QVERIFY(f.control(QStringLiteral("calls")).contains("--no-lock"));
        // The notification closing afterwards changes nothing.
        f.notifier.lockClosed();
        QVERIFY(!f.manager->isIdle());
    }

    void lockOfferKeepsTheDaemonUntilClosed()
    {
        Fixture f;
        f.create();
        f.setControl(QStringLiteral("mode"), "locked");
        QCOMPARE(f.mount(f.makeRepo(QStringLiteral("offer"))).error(), RequestError::ResticFailed);
        QVERIFY(!f.manager->isIdle());
        QSignalSpy changed(f.manager.get(), &MountManager::mountsChanged);
        f.notifier.lockClosed(); // dismissed or expired: the button is gone
        QVERIFY(f.manager->isIdle());
        QCOMPARE(changed.size(), 1); // tells Lifetime
        f.notifier.lockClosed(); // reported twice: counted once
        QCOMPARE(changed.size(), 1);
    }

    void lockOfferTimesOut()
    {
        // A server that never reports the notification closed can't keep
        // the daemon running for ever.
        Fixture f;
        f.lockOfferTimeout = std::chrono::milliseconds{200};
        f.create();
        f.setControl(QStringLiteral("mode"), "locked");
        QCOMPARE(f.mount(f.makeRepo(QStringLiteral("forgotten"))).error(), RequestError::ResticFailed);
        QVERIFY(!f.manager->isIdle());
        QVERIFY(waitFor([&] {
            return f.manager->isIdle();
        }));
        f.notifier.lockClosed(); // after the timeout: harmless
        QVERIFY(f.manager->isIdle());
    }

    void readOnlyRepositoryOffersMountWithoutLock()
    {
        Fixture f;
        f.create();
        f.setControl(QStringLiteral("mode"), "readonly");
        QCOMPARE(f.mount(f.makeRepo(QStringLiteral("ro"))).error(), RequestError::ResticFailed);
        QVERIFY(f.notifier.has(QStringLiteral("locked")));
        f.notifier.lockAction();
        QVERIFY(waitFor([&] {
            return !f.manager->mounts().empty() && f.manager->mounts()[0].state == MountState::Mounted;
        }));
    }

    void noLockSetting()
    {
        Fixture f;
        f.raw.noLock = true;
        f.canLock = false; // not the reason here: no "without lock" notice
        f.create();
        f.setControl(QStringLiteral("mode"), "locked");
        QVERIFY(f.mount(f.makeRepo(QStringLiteral("nl"))));
        QVERIFY(f.control(QStringLiteral("calls")).contains("--no-lock"));
        QVERIFY(!f.notifier.has(QStringLiteral("locked")));
        QVERIFY(!f.notifier.has(QStringLiteral("mountedWithoutLock")));
    }

    void unlockableLocationMountsWithoutLock()
    {
        // kio-fuse on smb://: restic would retry its lock for minutes.
        Fixture f;
        f.canLock = false;
        f.create();
        f.setControl(QStringLiteral("mode"), "locked"); // fails unless --no-lock
        const QString repo = f.makeRepo(QStringLiteral("smb"));
        QVERIFY(f.mount(repo));
        QVERIFY(f.control(QStringLiteral("calls")).contains("--no-lock"));
        QVERIFY(!f.notifier.has(QStringLiteral("locked")));
        QVERIFY(f.notifier.has(QStringLiteral("mountedWithoutLock")));
        QCOMPARE(f.notifier.events.back().repository, QFileInfo(repo).canonicalFilePath());
    }

    void lockableLocationMountsWithLock()
    {
        Fixture f;
        f.create();
        QVERIFY(f.mount(f.makeRepo(QStringLiteral("local"))));
        QVERIFY(!f.control(QStringLiteral("calls")).contains("--no-lock"));
        QVERIFY(!f.notifier.has(QStringLiteral("mountedWithoutLock")));
    }

    void resticFailures_data()
    {
        QTest::addColumn<QByteArray>("mode");
        QTest::newRow("fail") << QByteArray("fail");
        QTest::newRow("missing") << QByteArray("missing");
        QTest::newRow("crash") << QByteArray("crash");
    }
    void resticFailures()
    {
        QFETCH(QByteArray, mode);
        Fixture f;
        f.create();
        f.setControl(QStringLiteral("mode"), mode);
        QCOMPARE(f.mount(f.makeRepo(QStringLiteral("f"))).error(), RequestError::ResticFailed);
        QVERIFY(f.notifier.has(QStringLiteral("resticError")));
        QVERIFY(f.manager->mounts().empty());
    }

    void lockedWithNoLockIsAnError()
    {
        // Exit 11 even with --no-lock: a plain error, no "Mount without lock".
        Fixture f;
        f.raw.noLock = true;
        f.create();
        f.setControl(QStringLiteral("mode"), "missing");
        QCOMPARE(f.mount(f.makeRepo(QStringLiteral("x"))).error(), RequestError::ResticFailed);
        QVERIFY(!f.notifier.has(QStringLiteral("locked")));
    }

    void cancelWhileMounting()
    {
        Fixture f;
        f.create();
        f.setControl(QStringLiteral("mode"), "hang");
        auto result = f.startMount(f.makeRepo(QStringLiteral("hang")));
        QVERIFY(waitFor([&] {
            return !f.control(QStringLiteral("calls")).isEmpty();
        }));
        f.notifier.actions.at(1)(); // Cancel on "Mounting…"
        QVERIFY(waitFor([&] {
            return result->has_value();
        }));
        QCOMPARE(result->value().error(), RequestError::Canceled);
        QVERIFY(f.manager->mounts().empty());
    }

    void cancelRacingTheMountAppearing_data()
    {
        QTest::addColumn<bool>("viaShutdown");
        QTest::newRow("Cancel") << false;
        QTest::newRow("shutdown") << true;
    }
    void cancelRacingTheMountAppearing()
    {
        // Cancel (or logout) kills restic, but the mount table event can be
        // handled before restic's exit is (review finding 4): the cancelled
        // mount must not be reported as mounted, nor opened.
        QFETCH(bool, viaShutdown);
        Fixture f;
        f.create();
        f.setControl(QStringLiteral("mode"), "hang");
        const QString repo = f.makeRepo(QStringLiteral("race"));
        auto result = f.startMount(repo);
        QVERIFY(waitFor([&] {
            return !f.control(QStringLiteral("calls")).isEmpty();
        }));
        if (viaShutdown) {
            f.manager->shutdown();
        } else {
            f.notifier.actions.at(1)();
        }
        // Same event-loop turn: the mount shows up before the exit is seen.
        const QString mp = mountPointFor(runtimeDirectory(f.runtime), repo);
        f.setControl(QStringLiteral("mountinfo"), "99 1 0:99 / " + mp.toUtf8() + " ro - fuse restic:1 ro\n");
        f.table.poke();
        QVERIFY(waitFor([&] {
            return result->has_value();
        }));
        QVERIFY(!result->value());
        QVERIFY(f.opener.opened.isEmpty());
        QVERIFY(!f.notifier.has(QStringLiteral("unexpectedUnmount")));
        QVERIFY(f.manager->mounts().empty());
        QVERIFY(!f.isMountedInTable(mp)); // the dead mount is cleaned up
    }

    void cancelLetsResticRemoveItsLock_data()
    {
        QTest::addColumn<bool>("viaShutdown");
        QTest::newRow("Cancel") << false;
        QTest::newRow("shutdown") << true;
    }
    void cancelLetsResticRemoveItsLock()
    {
        // Cancel/logout while restic is still loading: SIGINT, so restic can
        // remove its lock; SIGKILL left one behind (review finding 5).
        QFETCH(bool, viaShutdown);
        Fixture f;
        f.create();
        f.setControl(QStringLiteral("mode"), "loading");
        auto result = f.startMount(f.makeRepo(QStringLiteral("loading")));
        QVERIFY(waitFor([&] {
            return !f.control(QStringLiteral("calls")).isEmpty();
        }));
        QTest::qWait(200); // the fake has set up its SIGINT handler
        if (viaShutdown) {
            f.manager->shutdown();
        } else {
            f.notifier.actions.at(1)();
        }
        QVERIFY(waitFor([&] {
            return result->has_value();
        }));
        QVERIFY(!result->value());
        QVERIFY(QFileInfo::exists(f.ctl + QStringLiteral("/interrupted")));
        QVERIFY(f.manager->mounts().empty());
    }

    void cancelStubbornResticIsKilled()
    {
        // A restic that ignores SIGINT is killed after the stop timeout.
        Fixture f;
        f.stopTimeout = 300ms;
        f.create();
        f.setControl(QStringLiteral("mode"), "loading-stubborn");
        auto result = f.startMount(f.makeRepo(QStringLiteral("stubborn")));
        QVERIFY(waitFor([&] {
            return !f.control(QStringLiteral("calls")).isEmpty();
        }));
        f.notifier.actions.at(1)();
        QVERIFY(waitFor([&] {
            return result->has_value();
        }));
        QCOMPARE(result->value().error(), RequestError::Canceled);
    }

    void cancelWhileDialogOpen()
    {
        Fixture f;
        f.create();
        f.setControl(QStringLiteral("password"), "pw");
        auto result = f.startMount(f.makeRepo(QStringLiteral("dlg")));
        QVERIFY(waitFor([&] {
            return static_cast<bool>(f.ui.pendingPassword);
        }));
        f.notifier.actions.at(1)();
        QVERIFY(result->has_value());
        QCOMPARE(result->value().error(), RequestError::Canceled);
        // The dialog's late answer is ignored.
        std::exchange(f.ui.pendingPassword, {})(QStringLiteral("pw"), true);
        QTest::qWait(100);
        QVERIFY(f.manager->mounts().empty());
        // A late Cancel for a mount that is gone is ignored too.
        f.notifier.actions.at(1)();
    }

    void cancelBinaryDialogLate()
    {
        Fixture f;
        f.raw.resticExecutable = f.tmp.filePath(QStringLiteral("nope"));
        f.create();
        auto result = f.startMount(f.makeRepo(QStringLiteral("b")));
        QVERIFY(static_cast<bool>(f.ui.pendingBinary));
        f.notifier.actions.at(1)();
        QCOMPARE(result->value().error(), RequestError::Canceled);
        std::exchange(f.ui.pendingBinary, {})(std::nullopt);
        QVERIFY(f.manager->mounts().empty());
    }

    void unmountNormal()
    {
        Fixture f;
        f.create();
        const auto mp = f.mount(f.makeRepo(QStringLiteral("u")));
        QVERIFY(mp);
        QSignalSpy idle(f.manager.get(), &MountManager::becameIdle);
        // Two requests: the second joins the first.
        auto first = f.startUnmount(*mp);
        auto second = f.startUnmount(*mp);
        QCOMPARE(f.stateFile()[0].state, MountState::Unmounting);
        QVERIFY(waitFor([&] {
            return first->has_value() && second->has_value();
        }));
        QVERIFY(**first);
        QVERIFY(**second);
        QVERIFY(!f.isMountedInTable(*mp));
        QVERIFY(!QFileInfo::exists(*mp));
        QVERIFY(f.manager->isIdle());
        QCOMPARE(idle.size(), 1);
        QVERIFY(f.stateFile().empty());
        QCOMPARE(f.unmount(*mp).error(), RequestError::NotMounted);
    }

    void unmountWhileMountingIsRefused()
    {
        Fixture f;
        f.create();
        f.setControl(QStringLiteral("password"), "pw");
        const QString repo = f.makeRepo(QStringLiteral("m"));
        auto r = f.startMount(repo);
        QVERIFY(waitFor([&] {
            return static_cast<bool>(f.ui.pendingPassword);
        }));
        QCOMPARE(f.unmount(mountPointFor(runtimeDirectory(f.runtime), repo)).error(), RequestError::NotMounted);
        std::exchange(f.ui.pendingPassword, {})(std::nullopt, false);
    }

    void busyUnmount()
    {
        Fixture f;
        f.create();
        const auto mp = f.mount(f.makeRepo(QStringLiteral("busy")));
        QVERIFY(mp);
        f.busyUsers = {ProcessUse{.pid = 42, .name = QStringLiteral("okular")}};
        // Cancel: stays mounted.
        f.ui.busyAnswers = {false};
        QCOMPARE(f.unmount(*mp).error(), RequestError::Canceled);
        QCOMPARE(f.ui.busyRequests.back().front().name, QStringLiteral("okular"));
        QVERIFY(f.isMountedInTable(*mp));
        // Unmount anyway: lazy unmount first, then restic is stopped.
        f.ui.busyAnswers = {true};
        f.setControl(QStringLiteral("busy"));
        QVERIFY(f.unmount(*mp));
        QVERIFY(f.control(QStringLiteral("fusermount")).startsWith(QByteArray(QByteArray("-uz -- ") + mp->toUtf8())));
        QVERIFY(!f.isMountedInTable(*mp));
    }

    void busyDialogAnsweredAfterUnmount()
    {
        Fixture f;
        f.create();
        const auto mp = f.mount(f.makeRepo(QStringLiteral("late")));
        f.busyUsers = {ProcessUse{.pid = 7, .name = QStringLiteral("x")}};
        auto r = f.startUnmount(*mp);
        QVERIFY(static_cast<bool>(f.ui.pendingBusy));
        // Meanwhile it is unmounted another way: gone when the answer comes.
        f.busyUsers.clear();
        QVERIFY(f.unmount(*mp));
        std::exchange(f.ui.pendingBusy, {})(true);
        QCOMPARE(r->value().error(), RequestError::NotMounted);
    }

    void deadMountAfterBusyInterrupt()
    {
        // restic exits on SIGINT but can't unmount (busy): the dead mount is
        // cleaned up with a lazy unmount (verified behaviour, 2026-11-25).
        Fixture f;
        f.create();
        const auto mp = f.mount(f.makeRepo(QStringLiteral("dead")));
        f.setControl(QStringLiteral("busy"));
        QVERIFY(f.unmount(*mp));
        QVERIFY(f.control(QStringLiteral("fusermount")).contains("-uz"));
        QVERIFY(!f.isMountedInTable(*mp));
    }

    void resticIgnoresInterrupt()
    {
        Fixture f;
        f.stopTimeout = 300ms;
        f.create();
        f.setControl(QStringLiteral("mode"), "ignoreint");
        const auto mp = f.mount(f.makeRepo(QStringLiteral("stubborn")));
        QVERIFY(mp);
        QVERIFY(f.unmount(*mp)); // killed after stopTimeout, then lazily unmounted
        QVERIFY(!f.isMountedInTable(*mp));
    }

    void unexpectedExit()
    {
        Fixture f;
        f.create();
        const auto mp = f.mount(f.makeRepo(QStringLiteral("gone")));
        QVERIFY(mp);
        // Kill restic behind the daemon's back (like a crash or USB unplug).
        QProcess::execute(QStringLiteral("pkill"), {QStringLiteral("-KILL"), QStringLiteral("-f"), QStringLiteral("fake-restic.sh .*gone")});
        QVERIFY(waitFor([&] {
            return f.notifier.has(QStringLiteral("unexpectedUnmount"));
        }));
        QVERIFY(f.manager->mounts().empty());
        QVERIFY(!f.isMountedInTable(*mp)); // dead mount cleaned up
        QVERIFY(!QFileInfo::exists(*mp));
    }

    void idleUnmount()
    {
        Fixture f;
        f.raw.idleTimeoutMinutes = 2;
        f.create();
        const auto mp = f.mount(f.makeRepo(QStringLiteral("idle")));
        QVERIFY(mp);
        QCOMPARE(f.manager->idleRemaining(*mp), std::optional{std::chrono::seconds{2min}});
        // Busy: never idle.
        f.busyUsers = {ProcessUse{.pid = 1, .name = QStringLiteral("x")}};
        f.now += 10min;
        f.manager->checkIdle();
        QVERIFY(!f.notifier.has(QStringLiteral("idleWarning")));
        f.busyUsers.clear();
        // Warning one minute before; "Keep mounted" resets.
        f.now += 70s;
        f.manager->checkIdle();
        QVERIFY(f.notifier.has(QStringLiteral("idleWarning")));
        const Notifier::Id warning = f.notifier.next - 1;
        f.notifier.actions.at(warning)();
        QCOMPARE(f.notifier.closed.back(), warning);
        f.now += 70s;
        f.manager->checkIdle();
        // Pinned: not unmounted.
        f.manager->setPinned(*mp, true);
        QVERIFY(f.stateFile()[0].pinned);
        f.now += 1h;
        f.manager->checkIdle();
        QCOMPARE(f.manager->mounts()[0].state, MountState::Mounted);
        f.manager->setPinned(*mp, false);
        f.manager->setPinned(QStringLiteral("/unknown"), true);
        f.now += 1h;
        f.manager->checkIdle();
        QVERIFY(waitFor([&] {
            return f.manager->mounts().empty();
        }));
        QVERIFY(!f.isMountedInTable(*mp));
    }

    void fileManagerViewingKeepsTheMount()
    {
        // The reported bug: a Dolphin window showing the mount (it holds an
        // inotify watch, no open file) didn't count as using it.
        Fixture f;
        f.raw.idleTimeoutMinutes = 1;
        f.create();
        const auto mp = f.mount(f.makeRepo(QStringLiteral("viewed")));
        QVERIFY(mp);
        f.watchingUsers = {ProcessUse{.pid = 77, .name = QStringLiteral("dolphin")}};
        f.now += 1h;
        f.manager->checkIdle();
        QVERIFY(!f.notifier.has(QStringLiteral("idleWarning")));
        QCOMPARE(f.manager->mounts().at(0).state, MountState::Mounted);
        // The idle check asked about the mount's device (fake restic: 0:99).
        QCOMPARE(f.scannedDevices.back(), std::optional<quint64>{99});
        // Unmounting while Dolphin shows it: not "busy" (a watch doesn't
        // block unmounting), no question asked.
        QVERIFY(f.unmount(*mp));
        QVERIFY(f.ui.busyRequests.empty());
        QCOMPARE(f.scannedDevices.back(), std::nullopt);
    }

    void idleWarningClosesWhenTheMountIsUsedAgain()
    {
        // "Unmounting in 60 s" (a persistent notification) must go away once
        // the mount is in use again and won't be unmounted (review finding 7).
        Fixture f;
        f.raw.idleTimeoutMinutes = 2;
        f.create();
        QVERIFY(f.mount(f.makeRepo(QStringLiteral("warned"))));
        f.now += 70s;
        f.manager->checkIdle();
        QCOMPARE(f.notifier.events.back().kind, QStringLiteral("idleWarning"));
        const Notifier::Id first = f.notifier.next - 1;
        f.watchingUsers = {ProcessUse{.pid = 5, .name = QStringLiteral("dolphin")}};
        f.now += 10s;
        f.manager->checkIdle();
        QVERIFY(std::ranges::find(f.notifier.closed, first) != f.notifier.closed.end());
        // Idle again later: a new warning, the old one stays closed, and
        // the new one is closed too when the mount is unmounted.
        f.watchingUsers.clear();
        f.now += 100s;
        f.manager->checkIdle();
        const Notifier::Id second = f.notifier.next - 1;
        QVERIFY(second != first);
        f.now += 1min;
        f.manager->checkIdle();
        QVERIFY(waitFor([&] {
            return f.manager->mounts().empty();
        }));
        QVERIFY(std::ranges::find(f.notifier.closed, second) != f.notifier.closed.end());
    }

    void idleChecksAreScheduledAtDeadlines()
    {
        Fixture f;
        f.raw.idleTimeoutMinutes = 2;
        f.raw.checkIntervalSeconds = 90;
        f.create();
        QCOMPARE(f.manager->nextIdleCheck(), std::chrono::milliseconds{90s}); // nothing mounted
        const auto mp = f.mount(f.makeRepo(QStringLiteral("sched")));
        QVERIFY(mp);
        // The warning is due after 60 s: checked then, not after 90 s.
        QCOMPARE(f.manager->nextIdleCheck(), std::chrono::milliseconds{60s});
        // A late check (e.g. after suspend) warns with 7 s left and comes
        // back after 7 s, not a whole interval later (the reported bug).
        f.now += 113s;
        f.manager->checkIdle();
        QCOMPARE(f.notifier.events.back().kind, QStringLiteral("idleWarning"));
        QCOMPARE(f.notifier.events.back().details, QStringLiteral("7"));
        QCOMPARE(f.manager->nextIdleCheck(), std::chrono::milliseconds{7s});
        f.manager->keepMounted(*mp); // reset: the warning is 60 s away again
        QCOMPARE(f.manager->nextIdleCheck(), std::chrono::milliseconds{60s});
        f.now += 1h; // overdue: never sooner than the minimum
        f.manager->checkIdle();
        QVERIFY(f.manager->nextIdleCheck() >= MountManager::minIdleCheckInterval);
        QVERIFY(waitFor([&] {
            return f.manager->mounts().empty();
        }));
    }

    void idleTimerFiresByItself()
    {
        // No manual checkIdle(): the timer warns and unmounts on its own.
        Fixture f;
        f.raw.idleTimeoutMinutes = 1;
        f.raw.checkIntervalSeconds = 5;
        f.create();
        QVERIFY(f.mount(f.makeRepo(QStringLiteral("timer"))));
        f.now += 2min;
        QVERIFY(waitFor(
            [&] {
                return f.manager->mounts().empty();
            },
            15000));
    }

    void hugeIdleTimeoutDoesNotUnmountAtOnce()
    {
        // A hand-edited TimeoutMinutes beyond the limit falls back to the
        // default instead of overflowing (review finding 6).
        Fixture f;
        f.raw.idleTimeoutMinutes = 200000000;
        f.create();
        const auto mp = f.mount(f.makeRepo(QStringLiteral("huge")));
        QVERIFY(mp);
        QCOMPARE(f.manager->idleRemaining(*mp), std::optional{std::chrono::seconds{std::chrono::minutes{defaults::idleTimeoutMinutes}}});
        f.manager->checkIdle();
        QCOMPARE(f.manager->mounts().at(0).state, MountState::Mounted);
    }

    void rereadingUnchangedSettingsKeepsTheIdleSchedule()
    {
        // Re-reading unchanged settings must not restart the idle timer:
        // re-read more often than it runs, idle mounts were never checked.
        Fixture f;
        f.raw.idleTimeoutMinutes = 1;
        f.raw.checkIntervalSeconds = 5;
        f.create();
        QVERIFY(f.mount(f.makeRepo(QStringLiteral("reread"))));
        f.now += 2min;
        QElapsedTimer elapsed;
        elapsed.start();
        while (!f.manager->mounts().empty() && elapsed.elapsed() < 15000) {
            f.manager->applySettings();
            QTest::qWait(400);
        }
        QVERIFY(f.manager->mounts().empty());
        // A changed idle setting does reschedule.
        f.raw.checkIntervalSeconds = 90;
        f.manager->applySettings();
        QCOMPARE(f.manager->nextIdleCheck(), std::chrono::milliseconds{90s});
    }

    void settingsChangedBeforeAMountApplyToIdle()
    {
        // A Mount request re-reads all settings: the idle timeout too.
        Fixture f;
        f.create(); // 30 min default
        f.raw.idleTimeoutMinutes = 1;
        const auto mp = f.mount(f.makeRepo(QStringLiteral("late-config")));
        QCOMPARE(f.manager->idleRemaining(*mp), std::optional{std::chrono::seconds{60}});
    }

    void idleCheckSkipsMountsInProgress()
    {
        Fixture f;
        f.raw.idleTimeoutMinutes = 1;
        f.create();
        const auto mp = f.mount(f.makeRepo(QStringLiteral("a")));
        f.setControl(QStringLiteral("mode"), "ignoreint");
        auto r = f.startUnmount(*mp); // Unmounting
        QVERIFY(!f.ui.busyRequests.size());
        f.now += 1h;
        f.manager->checkIdle(); // Unmounting counts as busy: no second unmount
        QCOMPARE(f.manager->mounts().size(), 1u);
    }

    void openAndKeepMounted()
    {
        Fixture f;
        f.raw.openAfterMount = false;
        f.create();
        const auto mp = f.mount(f.makeRepo(QStringLiteral("o")));
        QVERIFY(f.opener.opened.isEmpty());
        f.manager->openMount(*mp, QStringLiteral("t"));
        f.manager->openMount(QStringLiteral("/not/ours"));
        QCOMPARE(f.opener.opened, QStringList{*mp});
        f.manager->keepMounted(*mp);
        f.manager->keepMounted(QStringLiteral("/not/ours"));
    }

    void unmountAllAndSettings()
    {
        Fixture f;
        f.create();
        QVERIFY(f.mount(f.makeRepo(QStringLiteral("one"))));
        QVERIFY(f.mount(f.makeRepo(QStringLiteral("two"))));
        QCOMPARE(f.manager->mounts().size(), 2u);
        f.raw.showTrayIcon = false;
        f.raw.checkIntervalSeconds = 5;
        QSignalSpy changed(f.manager.get(), &MountManager::mountsChanged);
        f.manager->applySettings();
        QVERIFY(!f.manager->settings().showTrayIcon);
        QVERIFY(changed.size() >= 1);
        f.manager->unmountAll();
        QVERIFY(waitFor([&] {
            return f.manager->mounts().empty();
        }));
    }

    void shutdownUnmountsEverything()
    {
        Fixture f;
        f.create();
        const auto mounted = f.mount(f.makeRepo(QStringLiteral("s1")));
        QVERIFY(mounted);
        // One mount waiting for a password, one with restic still starting.
        f.setControl(QStringLiteral("password"), "pw");
        auto waiting = f.startMount(f.makeRepo(QStringLiteral("s2")));
        QVERIFY(waitFor([&] {
            return static_cast<bool>(f.ui.pendingPassword);
        }));
        f.clearControl(QStringLiteral("password"));
        f.setControl(QStringLiteral("mode"), "hang");
        auto starting = f.startMount(f.makeRepo(QStringLiteral("s3")));
        QVERIFY(waitFor([&] {
            return f.control(QStringLiteral("calls")).contains("s3");
        }));
        QSignalSpy finished(f.manager.get(), &MountManager::shutdownFinished);
        f.manager->shutdown();
        QVERIFY(waitFor([&] {
            return finished.size() == 1;
        }));
        QCOMPARE(waiting->value().error(), RequestError::ShuttingDown);
        QVERIFY(starting->has_value() && !starting->value());
        QVERIFY(!f.isMountedInTable(*mounted));
        QVERIFY(f.manager->isIdle());
        QCOMPARE(f.mount(f.makeRepo(QStringLiteral("late"))).error(), RequestError::ShuttingDown);
    }

    void shutdownWhenIdleAndForced()
    {
        {
            Fixture f;
            f.create();
            QSignalSpy finished(f.manager.get(), &MountManager::shutdownFinished);
            f.manager->shutdown();
            QCOMPARE(finished.size(), 1);
        }
        {
            Fixture f;
            f.stopTimeout = 300ms;
            f.create();
            f.setControl(QStringLiteral("mode"), "ignoreint");
            QVERIFY(f.mount(f.makeRepo(QStringLiteral("stuck"))));
            auto r = f.startUnmount(f.manager->mounts()[0].mountPoint); // already Unmounting at shutdown
            QSignalSpy finished(f.manager.get(), &MountManager::shutdownFinished);
            f.manager->shutdown();
            QVERIFY(waitFor([&] {
                return finished.size() == 1;
            }));
        }
    }

    void cleanupLeftovers()
    {
        // Only mounts the old state file lists are ours to clean up: another
        // restic mount below the base folder is the user's (review finding 3).
        Fixture f;
        const QString base = runtimeDirectory(f.runtime);
        const QString fromState = base + QStringLiteral("/old-111");
        const QString usersOwn = base + QStringLiteral("/mine");
        const QString foreign = f.tmp.filePath(QStringLiteral("foreign"));
        for (const QString &dir : {fromState, usersOwn, foreign}) {
            QDir().mkpath(dir);
        }
        QVERIFY(
            writeStateFile(stateFilePath(f.runtime), {MountRecord{.mountPoint = fromState, .repository = QStringLiteral("/r"), .state = MountState::Mounted}}));
        f.setControl(QStringLiteral("mountinfo"),
                     "1 1 0:1 / " + fromState.toUtf8() + " ro - fuse restic:1 ro\n" + "1 1 0:1 / " + usersOwn.toUtf8() + " ro - fuse restic:2 ro\n"
                         + "1 1 0:1 / " + foreign.toUtf8() + " ro - fuse restic:3 ro\n");
        f.create();
        f.manager->cleanupLeftovers();
        QVERIFY(!f.isMountedInTable(fromState));
        QVERIFY(!QFileInfo::exists(fromState));
        QVERIFY(f.isMountedInTable(usersOwn)); // the user's own: untouched
        QVERIFY(QFileInfo::exists(usersOwn));
        QVERIFY(f.isMountedInTable(foreign));
        QVERIFY(f.stateFile().empty());
        QVERIFY(QFileInfo::exists(stateFilePath(f.runtime)));
    }

    void mountTableChangeWithoutRunningRestic()
    {
        // Spurious change notifications don't confuse the manager.
        Fixture f;
        f.create();
        f.table.poke();
        f.setControl(QStringLiteral("password"), "pw");
        auto r = f.startMount(f.makeRepo(QStringLiteral("p")));
        QVERIFY(waitFor([&] {
            return static_cast<bool>(f.ui.pendingPassword);
        }));
        f.table.poke(); // Mounting, but no restic running (dialog open)
        std::exchange(f.ui.pendingPassword, {})(std::nullopt, false);
    }
};

QTEST_GUILESS_MAIN(MountManagerTest)
#include "mountmanager_test.moc"
