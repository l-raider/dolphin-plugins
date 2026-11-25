// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mountinfo.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace resticmount;

class MountInfoTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void parseRealLines()
    {
        // Lines as seen on a real system (restic mount verified 2026-11-25).
        const QByteArray text =
            "22 1 0:21 / / rw,relatime shared:1 - btrfs /dev/nvme0n1p3 rw,ssd\n"
            "34 63 0:79 / /tmp/r/mnt ro,nosuid,nodev,relatime shared:601 - fuse restic:8432716274 ro,user_id=1000\n"
            "35 63 0:80 / /home/u/My\\040Files ro - fuse.sshfs host:/x\\134y rw\n";
        const auto table = parseMountInfo(text);
        QCOMPARE(table.size(), 3u);
        QCOMPARE(table[1].mountPoint, QStringLiteral("/tmp/r/mnt"));
        QCOMPARE(table[1].fsType, QStringLiteral("fuse"));
        QCOMPARE(table[1].source, QStringLiteral("restic:8432716274"));
        QCOMPARE(table[2].mountPoint, QStringLiteral("/home/u/My Files"));
        QCOMPARE(table[2].source, QStringLiteral("host:/x\\y"));
        QVERIFY(isFuse(table[1]));
        QVERIFY(isFuse(table[2]));
        QVERIFY(!isFuse(table[0]));
    }

    void optionalFields()
    {
        // Several optional fields before the separator.
        const auto table = parseMountInfo("1 2 0:3 / /m rw shared:1 master:2 - tmpfs tmpfs rw\n");
        QCOMPARE(table.size(), 1u);
        QCOMPARE(table[0].fsType, QStringLiteral("tmpfs"));
    }

    void malformedLines()
    {
        const QByteArray text =
            "\n"
            "garbage\n"
            "1 2 0:3 / /m rw\n" // no separator
            "1 2 - fuse src opts\n" // separator too early
            "1 2 0:3 / /m rw - fuse\n" // missing source
            "1 2 0:3 / /bad\\04 rw - fuse x\\9 o\n"; // broken escapes kept as text
        const auto table = parseMountInfo(text);
        QCOMPARE(table.size(), 1u);
        QCOMPARE(table[0].mountPoint, QStringLiteral("/bad\\04"));
        QCOMPARE(table[0].source, QStringLiteral("x\\9"));
    }

    void escapeNotOctal()
    {
        const auto table = parseMountInfo("1 2 0:3 / /a\\08x rw - fuse s o\n");
        QCOMPARE(table.size(), 1u);
        QCOMPARE(table[0].mountPoint, QStringLiteral("/a\\08x"));
        const auto table2 = parseMountInfo("1 2 0:3 / /a\\0x8 rw - fuse s o\n");
        QCOMPARE(table2[0].mountPoint, QStringLiteral("/a\\0x8"));
        const auto table3 = parseMountInfo("1 2 0:3 / /a\\x88 rw - fuse s o\n");
        QCOMPARE(table3[0].mountPoint, QStringLiteral("/a\\x88"));
    }

    void readFromFile()
    {
        QTemporaryDir tmp;
        const QString path = tmp.filePath(QStringLiteral("mountinfo"));
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("1 2 0:3 / /m rw - fuse restic:1 ro\n");
        f.close();
        QCOMPARE(readMountInfo(path).size(), 1u);
        QVERIFY(readMountInfo(tmp.filePath(QStringLiteral("missing"))).empty());
        // The real one is readable and has at least "/".
        QVERIFY(findMount(readMountInfo(), QStringLiteral("/")).has_value());
    }

    void findStacked()
    {
        const auto table = parseMountInfo(
            "1 2 0:3 / /m rw - tmpfs a rw\n"
            "4 1 0:5 / /m rw - fuse b rw\n");
        const auto found = findMount(table, QStringLiteral("/m"));
        QVERIFY(found);
        QCOMPARE(found->source, QStringLiteral("b"));
        QVERIFY(!findMount(table, QStringLiteral("/other")));
    }

    void devices()
    {
        // The kernel's internal encoding, as /proc/<pid>/fdinfo prints "sdev:".
        QCOMPARE(kernelDevice("0:80"), quint64{0x50});
        QCOMPARE(kernelDevice("259:3"), (quint64{259} << 20) | 3);
        QCOMPARE(kernelDevice("x"), quint64{0});
        QCOMPARE(kernelDevice("1:y"), quint64{0});
        QCOMPARE(kernelDevice("z:1"), quint64{0});
        QCOMPARE(kernelDevice("1:2:3"), quint64{0});
        const auto table = parseMountInfo("34 63 0:79 / /tmp/r/mnt ro - fuse restic:1 ro\n");
        QCOMPARE(table.at(0).device, quint64{0x4f});
    }

    void sameOrBelow()
    {
        QVERIFY(isSameOrBelow(QStringLiteral("/a/b"), QStringLiteral("/a/b")));
        QVERIFY(isSameOrBelow(QStringLiteral("/a/b/c"), QStringLiteral("/a/b")));
        QVERIFY(isSameOrBelow(QStringLiteral("/a/b/c"), QStringLiteral("/a/b/")));
        QVERIFY(!isSameOrBelow(QStringLiteral("/a/bc"), QStringLiteral("/a/b")));
        QVERIFY(!isSameOrBelow(QStringLiteral("/a"), QStringLiteral("/a/b")));
        QVERIFY(!isSameOrBelow(QStringLiteral("/a"), QString()));
        QVERIFY(!isSameOrBelow(QString(), QStringLiteral("/a")));
    }
};

QTEST_GUILESS_MAIN(MountInfoTest)
#include "mountinfo_test.moc"
