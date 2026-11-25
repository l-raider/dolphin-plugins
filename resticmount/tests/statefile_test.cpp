// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "statefile.h"

#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

using namespace resticmount;

namespace
{
std::vector<MountRecord> sample()
{
    return {
        MountRecord{.mountPoint = QStringLiteral("/run/m/a-1"), .repository = QStringLiteral("/r/a"), .state = MountState::Mounting, .pinned = false},
        MountRecord{.mountPoint = QStringLiteral("/run/m/b-2"), .repository = QStringLiteral("/r/b"), .state = MountState::Mounted, .pinned = true},
        MountRecord{.mountPoint = QStringLiteral("/run/m/c-3"), .repository = QStringLiteral("/r/c"), .state = MountState::Unmounting, .pinned = false},
    };
}
} // namespace

class StateFileTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void roundTrip()
    {
        const auto records = sample();
        const auto parsed = parseState(serializeState(records));
        QVERIFY(parsed);
        QCOMPARE(*parsed, records);
        QVERIFY(parseState(serializeState({}))->empty());
    }

    void invalid_data()
    {
        QTest::addColumn<QByteArray>("json");
        QTest::newRow("not json") << QByteArray("{");
        QTest::newRow("array") << QByteArray("[]");
        QTest::newRow("version") << QByteArray(R"({"version":2,"mounts":[]})");
        QTest::newRow("no mounts") << QByteArray(R"({"version":1})");
        QTest::newRow("entry not object") << QByteArray(R"({"version":1,"mounts":[1]})");
        QTest::newRow("bad state") << QByteArray(R"({"version":1,"mounts":[{"mountPoint":"/a","repository":"/b","state":"x","pinned":false}]})");
        QTest::newRow("missing pinned") << QByteArray(R"({"version":1,"mounts":[{"mountPoint":"/a","repository":"/b","state":"mounted"}]})");
        QTest::newRow("relative") << QByteArray(R"({"version":1,"mounts":[{"mountPoint":"a","repository":"/b","state":"mounted","pinned":false}]})");
        QTest::newRow("relative repo") << QByteArray(R"({"version":1,"mounts":[{"mountPoint":"/a","repository":"b","state":"mounted","pinned":false}]})");
        QTest::newRow("number path") << QByteArray(R"({"version":1,"mounts":[{"mountPoint":1,"repository":"/b","state":"mounted","pinned":false}]})");
    }
    void invalid()
    {
        QFETCH(QByteArray, json);
        QVERIFY(!parseState(json));
    }

    void writeAndRead()
    {
        QTemporaryDir tmp;
        const QString path = tmp.filePath(QStringLiteral("sub/dir/mounts.json"));
        QVERIFY(writeStateFile(path, sample()));
        QCOMPARE(readStateFile(path), sample());
        QCOMPARE(QFileInfo(path).permissions() & (QFileDevice::ReadGroup | QFileDevice::ReadOther), QFileDevice::Permissions{});
        QCOMPARE(QFileInfo(tmp.filePath(QStringLiteral("sub/dir"))).permissions() & QFileDevice::ExeOther, QFileDevice::Permissions{});
        // Missing and garbage files give no records.
        QVERIFY(readStateFile(tmp.filePath(QStringLiteral("missing.json"))).empty());
        QFile garbage(tmp.filePath(QStringLiteral("garbage.json")));
        QVERIFY(garbage.open(QIODevice::WriteOnly));
        garbage.write("nope");
        garbage.close();
        QVERIFY(readStateFile(garbage.fileName()).empty());
    }

    void writeFailures()
    {
        QTemporaryDir tmp;
        // Parent is a file: mkpath fails.
        QFile file(tmp.filePath(QStringLiteral("file")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        QVERIFY(!writeStateFile(tmp.filePath(QStringLiteral("file/mounts.json")), sample()));
        // The target is an existing directory: the save can't replace it.
        QVERIFY(QDir(tmp.path()).mkpath(QStringLiteral("isdir/mounts.json")));
        QVERIFY(!writeStateFile(tmp.filePath(QStringLiteral("isdir/mounts.json")), sample()));
    }

    void confirmed()
    {
        const auto table = parseMountInfo(
            "1 2 0:3 / /run/m/a-1 ro - fuse restic:1 ro\n"
            "1 2 0:3 / /run/m/b-2 ro - fuse restic:2 ro\n"
            "1 2 0:3 / /run/m/c-3 ro - ext4 /dev/x ro\n");
        auto records = sample();
        records.push_back(MountRecord{.mountPoint = QStringLiteral("/run/m/d-4"), .repository = QStringLiteral("/r/d"), .state = MountState::Mounted});
        const auto result = confirmedMounts(records, table);
        // a: still Mounting; b: confirmed; c: not FUSE; d: not mounted at all.
        QCOMPARE(result.size(), 1u);
        QCOMPARE(result[0].repository, QStringLiteral("/r/b"));
    }
};

QTEST_GUILESS_MAIN(StateFileTest)
#include "statefile_test.moc"
