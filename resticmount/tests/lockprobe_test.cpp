// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lockprobe.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <cerrno>
#include <sys/stat.h>

using namespace resticmount;

class LockProbeTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void chmodErrors()
    {
        // restic ignores permission errors; read-only fails fast in restic.
        QVERIFY(chmodErrorAllowsLocking(EPERM));
        QVERIFY(chmodErrorAllowsLocking(EACCES));
        QVERIFY(chmodErrorAllowsLocking(EROFS));
        // kio-fuse on smb:// gives ENOTTY; restic retries its lock for minutes.
        QVERIFY(!chmodErrorAllowsLocking(ENOTTY));
        QVERIFY(!chmodErrorAllowsLocking(ENOSYS));
        QVERIFY(!chmodErrorAllowsLocking(EOPNOTSUPP));
        QVERIFY(!chmodErrorAllowsLocking(EIO));
    }

    void probe()
    {
        QTemporaryDir tmp;
        const QString config = tmp.filePath(QStringLiteral("config"));
        QFile file(config);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        QVERIFY(::chmod(QFile::encodeName(config).constData(), 0440) == 0);
        QVERIFY(resticCanLock(tmp.path()));
        // The probe changes nothing.
        struct stat st {};
        QCOMPARE(::stat(QFile::encodeName(config).constData(), &st), 0);
        QCOMPARE(st.st_mode & 07777, 0440U);
    }

    void unprobeableCountsAsLockable()
    {
        QTemporaryDir tmp;
        QVERIFY(resticCanLock(tmp.path())); // no config: restic reports that
        // Someone else's config: chmod gives EPERM (as root it just works).
        QVERIFY(QFile::link(QStringLiteral("/etc/passwd"), tmp.filePath(QStringLiteral("config"))));
        QVERIFY(resticCanLock(tmp.path()));
    }
};

QTEST_GUILESS_MAIN(LockProbeTest)
#include "lockprobe_test.moc"
