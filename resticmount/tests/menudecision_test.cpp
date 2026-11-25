// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "menudecision.h"

#include <QTest>

using namespace resticmount;

namespace
{
const MountRecord mounted{.mountPoint = QStringLiteral("/run/m/backup-1"), .repository = QStringLiteral("/data/backup"), .state = MountState::Mounted};

bool yes(const QString &)
{
    return true;
}
bool no(const QString &)
{
    return false;
}
} // namespace

class MenuDecisionTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void notMountedRepo()
    {
        const MenuInput in{.path = QStringLiteral("/data/other"), .canonicalPath = QStringLiteral("/data/other"), .mounts = {mounted}};
        QCOMPARE(decideMenu(in, yes), (MenuDecision{.mountRepository = QStringLiteral("/data/other")}));
        QVERIFY(decideMenu(in, no).isEmpty());
    }

    void mountedRepo()
    {
        // Reached through a symlink: the canonical path matches.
        int repoChecks = 0;
        const MenuInput in{.path = QStringLiteral("/home/u/link-to-backup"), .canonicalPath = QStringLiteral("/data/backup"), .mounts = {mounted}};
        const MenuDecision d = decideMenu(in, [&repoChecks](const QString &) {
            ++repoChecks;
            return true;
        });
        QCOMPARE(d, (MenuDecision{.openMountPoint = mounted.mountPoint, .unmountMountPoint = mounted.mountPoint}));
        QCOMPARE(repoChecks, 0);
    }

    void insideOurMount()
    {
        for (const QString &path : {QStringLiteral("/run/m/backup-1"), QStringLiteral("/run/m/backup-1/snapshots/latest/home/u/old-repo")}) {
            const MenuInput in{.path = path, .canonicalPath = path, .isSlow = true, .skipSlowFilesystems = true, .mounts = {mounted}};
            // "Unmount" only, even for a repository inside a snapshot, and
            // even with SkipSlowFilesystems (our mounts are FUSE = slow).
            QCOMPARE(decideMenu(in, yes), (MenuDecision{.unmountMountPoint = mounted.mountPoint}));
        }
        // Through a symlink into the mount.
        const MenuInput viaLink{.path = QStringLiteral("/home/u/m"), .canonicalPath = QStringLiteral("/run/m/backup-1/ids"), .mounts = {mounted}};
        QCOMPARE(decideMenu(viaLink, yes).unmountMountPoint, mounted.mountPoint);
    }

    void slowFilesystems()
    {
        MenuInput in{.path = QStringLiteral("/mnt/nas/repo"), .canonicalPath = QStringLiteral("/mnt/nas/repo"), .isSlow = true};
        QCOMPARE(decideMenu(in, yes).mountRepository, in.path); // default: checked anyway
        in.skipSlowFilesystems = true;
        QVERIFY(decideMenu(in, yes).isEmpty());
        in.isSlow = false; // the setting only applies to slow folders
        QCOMPARE(decideMenu(in, yes).mountRepository, in.path);
    }

    void unresolvablePath()
    {
        const MenuInput in{.path = QStringLiteral("/gone"),
                           .canonicalPath = {},
                           .mounts = {MountRecord{.mountPoint = QStringLiteral("/m"), .repository = QString()}}};
        QVERIFY(decideMenu(in, no).isEmpty());
    }
};

QTEST_GUILESS_MAIN(MenuDecisionTest)
#include "menudecision_test.moc"
