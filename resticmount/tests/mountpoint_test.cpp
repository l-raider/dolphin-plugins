// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mountpoint.h"

#include <QTest>

using namespace resticmount;

class MountPointTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void runtimePaths()
    {
        QCOMPARE(runtimeDirectory(QStringLiteral("/run/user/1000")), QStringLiteral("/run/user/1000/dolphin-restic-mount"));
        QCOMPARE(runtimeDirectory(QStringLiteral("/run/user/1000/")), QStringLiteral("/run/user/1000/dolphin-restic-mount"));
        QVERIFY(runtimeDirectory(QString()).isEmpty());
        QCOMPARE(stateFilePath(QStringLiteral("/run/user/1000")), QStringLiteral("/run/user/1000/dolphin-restic-mount/mounts.json"));
        QVERIFY(stateFilePath(QString()).isEmpty());
    }

    void sanitize_data()
    {
        QTest::addColumn<QString>("in");
        QTest::addColumn<QString>("out");
        QTest::newRow("plain") << QStringLiteral("backup") << QStringLiteral("backup");
        QTest::newRow("spaces kept") << QStringLiteral("my backup") << QStringLiteral("my backup");
        QTest::newRow("control") << QStringLiteral("a\nb\tc") << QStringLiteral("a_b_c");
        QTest::newRow("slash") << QStringLiteral("a/b") << QStringLiteral("a_b");
        QTest::newRow("hidden") << QStringLiteral(".restic") << QStringLiteral("_restic");
        QTest::newRow("empty") << QString() << QStringLiteral("repository");
        QTest::newRow("long") << QString(100, QLatin1Char('x')) << QString(64, QLatin1Char('x'));
    }
    void sanitize()
    {
        QFETCH(QString, in);
        QFETCH(QString, out);
        QCOMPARE(sanitizeFolderName(in), out);
    }

    void sanitizeKeepsSurrogatePairs()
    {
        // 63 ASCII + an emoji (2 code units) crossing the 64 limit.
        const QString name = QString(63, QLatin1Char('a')) + QString::fromUtf8("\xF0\x9F\x98\x80") + QStringLiteral("zzz");
        const QString out = sanitizeFolderName(name);
        QCOMPARE(out, QString(63, QLatin1Char('a')));
        QVERIFY(!out.back().isHighSurrogate());
    }

    void mountPoints()
    {
        const QString a = mountPointFor(QStringLiteral("/run/user/1000/dolphin-restic-mount/"), QStringLiteral("/home/u/backup"));
        QVERIFY(a.startsWith(QStringLiteral("/run/user/1000/dolphin-restic-mount/backup-")));
        QCOMPARE(a.size(), QStringLiteral("/run/user/1000/dolphin-restic-mount/backup-").size() + pathHashLength);
        // Copies of a repo at different paths get different mount points.
        const QString b = mountPointFor(QStringLiteral("/base"), QStringLiteral("/mnt/usb/backup"));
        QCOMPARE(b.section(QLatin1Char('/'), -1).left(7), QStringLiteral("backup-"));
        QVERIFY(pathHash(QStringLiteral("/home/u/backup")) != pathHash(QStringLiteral("/mnt/usb/backup")));
        // Stable.
        QCOMPARE(pathHash(QStringLiteral("/x")), pathHash(QStringLiteral("/x")));
        QCOMPARE(pathHash(QStringLiteral("/x")).size(), pathHashLength);
        // Root has no folder name.
        QVERIFY(mountPointFor(QStringLiteral("/base"), QStringLiteral("/")).startsWith(QStringLiteral("/base/repository-")));
    }

    void walletKeys()
    {
        QCOMPARE(walletKey("abc"), QStringLiteral("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    }
};

QTEST_GUILESS_MAIN(MountPointTest)
#include "mountpoint_test.moc"
