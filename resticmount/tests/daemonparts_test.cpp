// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

// The small daemon parts: Lifetime, ConfigFileWatcher, messages, D-Bus error
// names, ResticProcess, UnixSignals/hardening, FuseUnmounter, ProcMountTable.

#include "configfilewatcher.h"
#include "daemontypes.h"
#include "lifetime.h"
#include "messages.h"
#include "procmounttable.h"
#include "resticprocess.h"
#include "systemservices.h"
#include "unixsignals.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <array>
#include <csignal>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace resticmount;
using namespace std::chrono_literals;

namespace
{
QString script(const QTemporaryDir &tmp, const QString &name, const QByteArray &body)
{
    const QString path = tmp.filePath(name);
    QFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.write("#!/bin/bash\n" + body + '\n');
    }
    f.close();
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    return path;
}
} // namespace

class DaemonPartsTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void lifetime()
    {
        const Lifetime defaults; // the default grace period
        Lifetime life(50ms);
        QSignalSpy quit(&life, &Lifetime::quitRequested);
        // Idle from the start: quits after the grace period.
        QVERIFY(quit.wait(1000));
        life.setIdle(false);
        QVERIFY(!quit.wait(150));
        life.setIdle(true);
        life.hold();
        QVERIFY(!quit.wait(150));
        life.release();
        QVERIFY(quit.wait(1000));
        life.release(); // unbalanced release is harmless
    }

    void configWatcher()
    {
        QTemporaryDir tmp;
        const QString path = tmp.filePath(QStringLiteral("cfg/dolphin-resticmountrc"));
        ConfigFileWatcher watcher(path);
        QSignalSpy changed(&watcher, &ConfigFileWatcher::changed);
        // Created.
        {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[Idle]\nTimeoutMinutes=5\n");
        }
        QVERIFY(changed.wait(3000));
        // Edited in place.
        {
            QFile f(path);
            QVERIFY(f.open(QIODevice::Append));
            f.write("WarnBeforeUnmount=false\n");
        }
        QVERIFY(changed.wait(3000));
        // Replaced like an editor does (write new file, rename over).
        {
            QFile f(path + QStringLiteral(".new"));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[Idle]\nTimeoutMinutes=7\n");
        }
        QVERIFY(QFile::remove(path));
        QVERIFY(QFile::rename(path + QStringLiteral(".new"), path));
        QVERIFY(changed.wait(3000));
        QFile f(path);
        QVERIFY(f.open(QIODevice::Append));
        f.write("x=1\n");
        f.close();
        QVERIFY(changed.wait(3000));

        // Other programs' settings in the same directory are not a change.
        changed.clear();
        for (int i = 0; i < 3; ++i) {
            const QString other = tmp.filePath(QStringLiteral("cfg/otherapprc"));
            {
                QFile o(other + QStringLiteral(".new"));
                QVERIFY(o.open(QIODevice::WriteOnly));
                o.write("[General]\nx=" + QByteArray::number(i) + "\n");
            }
            QFile::remove(other);
            QVERIFY(QFile::rename(other + QStringLiteral(".new"), other));
        }
        QVERIFY(!changed.wait(1000));
        // Removing our file is one.
        QVERIFY(QFile::remove(path));
        QVERIFY(changed.wait(3000));
    }

    void errorNames()
    {
        const std::vector<std::pair<RequestError, QString>> names{
            {RequestError::NotARepository, QStringLiteral("NotARepository")},
            {RequestError::InsideMount, QStringLiteral("InsideMount")},
            {RequestError::NoBaseDirectory, QStringLiteral("NoBaseDirectory")},
            {RequestError::AlreadyInProgress, QStringLiteral("AlreadyInProgress")},
            {RequestError::AlreadyMounted, QStringLiteral("AlreadyMounted")},
            {RequestError::NotMounted, QStringLiteral("NotMounted")},
            {RequestError::Canceled, QStringLiteral("Canceled")},
            {RequestError::WrongPassword, QStringLiteral("WrongPassword")},
            {RequestError::ResticFailed, QStringLiteral("ResticFailed")},
            {RequestError::ResticUnusable, QStringLiteral("ResticUnusable")},
            {RequestError::MountPointFailed, QStringLiteral("MountPointFailed")},
            {RequestError::ShuttingDown, QStringLiteral("ShuttingDown")},
        };
        QStringList texts;
        for (const auto &[error, name] : names) {
            QCOMPARE(dbusErrorName(error), QStringLiteral("org.kde.DolphinResticMount.Error.") + name);
            const QString text = messages::requestErrorText(error);
            QVERIFY(!text.isEmpty());
            texts << text;
        }
        texts.removeDuplicates();
        QCOMPARE(texts.size(), static_cast<qsizetype>(names.size()));
    }

    void messageTexts()
    {
        using R = AuthStep::DialogReason;
        QVERIFY(messages::passwordDialogMessage(R::None).isEmpty());
        QVERIFY(!messages::passwordDialogMessage(R::StoredRejected).isEmpty());
        QVERIFY(!messages::passwordDialogMessage(R::WrongPassword).isEmpty());
        QVERIFY(messages::passwordPrompt(QStringLiteral("/r/x")).contains(QStringLiteral("/r/x")));

        const std::vector<BinaryProblem> problems{BinaryProblem::NotFoundInPath,
                                                  BinaryProblem::NotAbsolute,
                                                  BinaryProblem::Missing,
                                                  BinaryProblem::NotAFile,
                                                  BinaryProblem::NotExecutable,
                                                  BinaryProblem::VersionFailed,
                                                  BinaryProblem::TooOld};
        for (const BinaryProblem p : problems) {
            QVERIFY(!messages::binaryErrorTitle(p).isEmpty());
            const QString text = messages::binaryErrorExplanation({.problem = p, .path = QStringLiteral("/opt/restic"), .detail = {}});
            QVERIFY(!text.isEmpty());
            if (p != BinaryProblem::NotFoundInPath) {
                QVERIFY2(text.contains(QStringLiteral("/opt/restic")), qPrintable(text));
            }
        }
        QVERIFY(messages::binaryErrorExplanation({.problem = BinaryProblem::VersionFailed, .path = QStringLiteral("/x"), .detail = QStringLiteral("garbage")})
                    .contains(QStringLiteral("garbage")));
        QVERIFY(messages::binaryErrorExplanation({.problem = BinaryProblem::TooOld, .path = QStringLiteral("/x"), .detail = QStringLiteral("restic 0.16.0")})
                    .contains(QStringLiteral("0.17.0")));
        const QString fix = messages::binaryErrorFix(QStringLiteral("/home/u/.config/dolphin-resticmountrc"));
        QVERIFY(fix.contains(QStringLiteral("/home/u/.config/dolphin-resticmountrc")));
        QVERIFY(fix.contains(QStringLiteral("[Mount]")));
        QVERIFY(fix.contains(QStringLiteral("ResticExecutable=")));

        for (const ResticExit e :
             {ResticExit::Success, ResticExit::Failed, ResticExit::RepoMissing, ResticExit::Locked, ResticExit::WrongPassword, ResticExit::Crashed}) {
            QVERIFY(!messages::resticFailure(e, {}).isEmpty());
            QVERIFY(messages::resticFailure(e, QStringLiteral("Fatal: x")).endsWith(QStringLiteral("Fatal: x")));
        }
        const QString busy = messages::busyUnmountText(QStringLiteral("/m"), {{.pid = 5, .name = QStringLiteral("okular")}, {.pid = 6, .name = {}}});
        QVERIFY(busy.contains(QStringLiteral("okular (process 5)")));
        QVERIFY(busy.contains(QStringLiteral("process 6")));
        // The programs are on separate lines, not joined by a visible "<nl/>"
        // (review finding 8: the markup was escaped as text).
        QVERIFY2(!busy.contains(QStringLiteral("nl/")), qPrintable(busy));
        QVERIFY2(busy.contains(QStringLiteral("okular (process 5)<br/>process 6")), qPrintable(busy));
        QVERIFY(messages::idleWarningText(QStringLiteral("/r/x"), 60s).contains(QStringLiteral("60")));
    }

    void resticProcess()
    {
        QTemporaryDir tmp;
        const QString echo = script(tmp, QStringLiteral("echo"), "IFS= read -r pw; printf '%s' \"$pw\" > \"$1\"; echo 'some error' >&2; exit 3");
        ResticProcess p;
        QSignalSpy finished(&p, &ResticProcess::finished);
        QProcessEnvironment env;
        env.insert(QStringLiteral("PATH"), QStringLiteral("/usr/bin:/bin"));
        p.start(echo, {tmp.filePath(QStringLiteral("out"))}, env, QStringLiteral("päss word"));
        QVERIFY(finished.wait(5000));
        QCOMPARE(finished.at(0).at(0).toInt(), 3);
        QCOMPARE(finished.at(0).at(1).toBool(), false);
        QCOMPARE(p.errorOutput(), QStringLiteral("some error"));
        QFile out(tmp.filePath(QStringLiteral("out")));
        QVERIFY(out.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(out.readAll()), QStringLiteral("päss word"));
        QVERIFY(!p.isRunning());
        p.interrupt(); // not running: nothing happens
    }

    void resticProcessNoPasswordAndInterrupt()
    {
        QTemporaryDir tmp;
        const QString loop =
            script(tmp,
                   QStringLiteral("loop"),
                   "if read -r x; then echo got >&2; fi; head -c 6000 /dev/zero | tr '\\0' e >&2; trap 'exit 7' INT; while :; do sleep 0.05; done");
        ResticProcess p;
        QSignalSpy finished(&p, &ResticProcess::finished);
        p.start(loop, {}, QProcessEnvironment::systemEnvironment(), std::nullopt);
        QVERIFY(p.isRunning());
        QVERIFY(p.pid() > 0);
        QTest::qWait(300);
        p.interrupt();
        QVERIFY(finished.wait(5000));
        QCOMPARE(finished.at(0).at(0).toInt(), 7);
        // stdin was closed at once (no "got"), stderr capped.
        QVERIFY(p.errorOutput().size() <= ResticProcess::stderrLimit);
        QVERIFY(!p.errorOutput().contains(QStringLiteral("got")));
    }

    void resticProcessKillAndFailedStart()
    {
        QTemporaryDir tmp;
        {
            ResticProcess p;
            QSignalSpy finished(&p, &ResticProcess::finished);
            p.start(QStringLiteral("/nonexistent/restic"), {}, QProcessEnvironment::systemEnvironment(), QStringLiteral("x"));
            QVERIFY(finished.size() == 1 || finished.wait(5000));
            QCOMPARE(finished.at(0).at(0).toInt(), -1);
            QCOMPARE(finished.at(0).at(1).toBool(), true);
            QVERIFY(!p.errorOutput().isEmpty());
        }
        {
            ResticProcess p;
            QSignalSpy finished(&p, &ResticProcess::finished);
            p.start(script(tmp, QStringLiteral("sleeper"), "exec sleep 30"), {}, QProcessEnvironment::systemEnvironment(), std::nullopt);
            p.kill();
            QVERIFY(finished.wait(5000));
            QCOMPARE(finished.at(0).at(1).toBool(), true);
        }
        {
            // Destroyed while running: killed and reaped.
            auto p = std::make_unique<ResticProcess>();
            p->start(script(tmp, QStringLiteral("sleeper2"), "exec sleep 30"), {}, QProcessEnvironment::systemEnvironment(), std::nullopt);
            QVERIFY(p->isRunning());
            p.reset();
        }
    }

    void unixSignals()
    {
        constexpr std::array handled{SIGHUP, SIGUSR2};
        UnixSignals handler(handled);
        QSignalSpy received(&handler, &UnixSignals::received);
        ::raise(SIGUSR2);
        QVERIFY(received.wait(2000));
        QCOMPARE(received.at(0).at(0).toInt(), SIGUSR2);
    }

    void hardening()
    {
        // Harmless for the test process: no core dumps, no ptrace attach.
        QVERIFY(makeNonDumpable());
        QCOMPARE(::prctl(PR_GET_DUMPABLE), 0);
        setParentDeathSignal();
        int sig = 0;
        QCOMPARE(::prctl(PR_GET_PDEATHSIG, &sig), 0);
        QCOMPARE(sig, SIGTERM);
        ::prctl(PR_SET_PDEATHSIG, 0);
    }

    void fuseUnmounter()
    {
        QTemporaryDir tmp;
        const QString log = tmp.filePath(QStringLiteral("log"));
        FuseUnmounter ok(script(tmp, QStringLiteral("ok"), "echo \"$*\" >> " + log.toUtf8()));
        QVERIFY(ok.unmount(QStringLiteral("/m/a b"), false));
        QVERIFY(ok.unmount(QStringLiteral("/m/x"), true));
        QFile f(log);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("-u -- /m/a b\n-uz -- /m/x\n"));
        FuseUnmounter fails(script(tmp, QStringLiteral("fail"), "exit 1"));
        QVERIFY(!fails.unmount(QStringLiteral("/m"), false));
        FuseUnmounter hangs(script(tmp, QStringLiteral("hang"), "exec sleep 30"), 200ms);
        QVERIFY(!hangs.unmount(QStringLiteral("/m"), false));
        FuseUnmounter missing(QStringLiteral("/nonexistent/fusermount3"));
        QVERIFY(!missing.unmount(QStringLiteral("/m"), false));
    }

    void procMountTable()
    {
        ProcMountTable table;
        QVERIFY(findMount(table.entries(), QStringLiteral("/")).has_value());
    }
};

QTEST_GUILESS_MAIN(DaemonPartsTest)
#include "daemonparts_test.moc"
