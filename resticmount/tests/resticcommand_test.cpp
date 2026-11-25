// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "resticcommand.h"

#include <QTest>

using namespace resticmount;

class ResticCommandTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void arguments()
    {
        QCOMPARE(mountArguments({.repository = QStringLiteral("/r/repo"), .mountPoint = QStringLiteral("/m/x")}),
                 (QStringList{QStringLiteral("--repo=local:/r/repo"), QStringLiteral("mount"), QStringLiteral("--"), QStringLiteral("/m/x")}));
        QCOMPARE(mountArguments({.repository = QStringLiteral("/r"), .mountPoint = QStringLiteral("/m"), .noPassword = true, .noLock = true}),
                 (QStringList{QStringLiteral("--repo=local:/r"),
                              QStringLiteral("--insecure-no-password"),
                              QStringLiteral("--no-lock"),
                              QStringLiteral("mount"),
                              QStringLiteral("--"),
                              QStringLiteral("/m")}));
    }

    void oddPaths()
    {
        // A repo folder that looks like another backend stays local; a mount
        // point starting with '-' comes after "--"; spaces stay one argument.
        const QStringList args = mountArguments({.repository = QStringLiteral("/home/u/sftp:host:/x y"), .mountPoint = QStringLiteral("-weird dir")});
        QCOMPARE(args.first(), QStringLiteral("--repo=local:/home/u/sftp:host:/x y"));
        QCOMPARE(args.at(args.size() - 2), QStringLiteral("--"));
        QCOMPARE(args.last(), QStringLiteral("-weird dir"));
    }

    void environment()
    {
        QProcessEnvironment base;
        base.insert(QStringLiteral("PATH"), QStringLiteral("/usr/bin"));
        base.insert(QStringLiteral("RESTIC_PASSWORD"), QStringLiteral("x"));
        base.insert(QStringLiteral("RESTIC_PASSWORD_COMMAND"), QStringLiteral("x"));
        base.insert(QStringLiteral("RESTIC_PASSWORD_FILE"), QStringLiteral("x"));
        base.insert(QStringLiteral("RESTIC_REPOSITORY"), QStringLiteral("x"));
        base.insert(QStringLiteral("RESTIC_HOST"), QStringLiteral("x"));
        base.insert(QStringLiteral("RESTIC_CACHE_DIR"), QStringLiteral("/c"));
        base.insert(QStringLiteral("NOT_RESTIC_X"), QStringLiteral("y"));
        const QProcessEnvironment env = resticEnvironment(base);
        QStringList keys = env.keys();
        keys.sort();
        QCOMPARE(keys, (QStringList{QStringLiteral("NOT_RESTIC_X"), QStringLiteral("PATH"), QStringLiteral("RESTIC_CACHE_DIR")}));
    }

    void exits_data()
    {
        QTest::addColumn<int>("code");
        QTest::addColumn<bool>("crashed");
        QTest::addColumn<ResticExit>("expected");
        QTest::newRow("ok") << 0 << false << ResticExit::Success;
        QTest::newRow("1") << 1 << false << ResticExit::Failed;
        QTest::newRow("10") << 10 << false << ResticExit::RepoMissing;
        QTest::newRow("11") << 11 << false << ResticExit::Locked;
        QTest::newRow("12") << 12 << false << ResticExit::WrongPassword;
        QTest::newRow("other") << 3 << false << ResticExit::Failed;
        QTest::newRow("crash") << 0 << true << ResticExit::Crashed;
    }
    void exits()
    {
        QFETCH(int, code);
        QFETCH(bool, crashed);
        QFETCH(ResticExit, expected);
        QCOMPARE(classifyExit(code, crashed), expected);
    }

    void lockFailures()
    {
        QVERIFY(isLockFailure(ResticExit::Locked, {}));
        QVERIFY(isLockFailure(ResticExit::Failed, QStringLiteral("unable to create lock in backend: open .../locks/x: permission denied")));
        QVERIFY(!isLockFailure(ResticExit::Failed, QStringLiteral("Fatal: repository damaged")));
        QVERIFY(!isLockFailure(ResticExit::WrongPassword, QStringLiteral("unable to create lock")));
    }
};

QTEST_GUILESS_MAIN(ResticCommandTest)
#include "resticcommand_test.moc"
