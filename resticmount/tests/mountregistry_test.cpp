// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mountregistry.h"

#include <QTest>

using namespace resticmount;
using Begin = MountRegistry::BeginResult;

namespace
{
const QString repo = QStringLiteral("/r/a");
const QString mp = QStringLiteral("/m/a-1");
} // namespace

class MountRegistryTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void lifeCycle()
    {
        MountRegistry reg;
        QVERIFY(reg.isEmpty());
        QCOMPARE(reg.beginMount(repo, mp), Begin::Started);
        QCOMPARE(reg.findByRepository(repo)->state, MountState::Mounting);
        QCOMPARE(reg.findByMountPoint(mp)->repository, repo);
        // Duplicate requests are refused.
        QCOMPARE(reg.beginMount(repo, mp), Begin::AlreadyInProgress);
        QVERIFY(!reg.beginUnmount(mp));
        QVERIFY(reg.markMounted(repo));
        QVERIFY(!reg.markMounted(repo));
        QCOMPARE(reg.beginMount(repo, mp), Begin::AlreadyMounted);
        QVERIFY(reg.beginUnmount(mp));
        QVERIFY(!reg.beginUnmount(mp));
        QCOMPARE(reg.beginMount(repo, mp), Begin::AlreadyMounted);
        QVERIFY(reg.cancelUnmount(mp));
        QVERIFY(!reg.cancelUnmount(mp));
        QCOMPARE(reg.findByMountPoint(mp)->state, MountState::Mounted);
        QVERIFY(reg.setPinned(mp, true));
        QVERIFY(reg.findByMountPoint(mp)->pinned);
        QCOMPARE(reg.records().size(), 1u);
        QVERIFY(reg.remove(repo));
        QVERIFY(!reg.remove(repo));
        QVERIFY(reg.isEmpty());
    }

    void unknown()
    {
        MountRegistry reg;
        QVERIFY(!reg.markMounted(repo));
        QVERIFY(!reg.beginUnmount(mp));
        QVERIFY(!reg.cancelUnmount(mp));
        QVERIFY(!reg.setPinned(mp, true));
        QCOMPARE(reg.findByRepository(repo), nullptr);
        QCOMPARE(reg.findByMountPoint(mp), nullptr);
    }
};

QTEST_GUILESS_MAIN(MountRegistryTest)
#include "mountregistry_test.moc"
