// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "procscanner.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <array>
#include <unistd.h>

using namespace resticmount;

namespace
{
/// Builds a fake /proc entry for @p pid.
class FakeProc
{
public:
    explicit FakeProc(const QString &root, const QString &pid, const QString &comm = QStringLiteral("proc"))
        : m_dir(root + QLatin1Char('/') + pid)
    {
        QDir().mkpath(m_dir + QStringLiteral("/fd"));
        write(QStringLiteral("comm"), comm.toUtf8() + '\n');
        link(QStringLiteral("cwd"), QStringLiteral("/"));
        link(QStringLiteral("root"), QStringLiteral("/"));
    }
    void link(const QString &name, const QString &target) const
    {
        QFile::remove(m_dir + QLatin1Char('/') + name);
        QFile::link(target, m_dir + QLatin1Char('/') + name);
    }
    void write(const QString &name, const QByteArray &data) const
    {
        QFile f(m_dir + QLatin1Char('/') + name);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(data);
    }
    [[nodiscard]] QString dir() const
    {
        return m_dir;
    }

private:
    QString m_dir;
};

const QString mnt = QStringLiteral("/run/user/1/dolphin-restic-mount/backup-abc");
} // namespace

class ProcScannerTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void finds()
    {
        QTemporaryDir tmp;
        const QString root = tmp.path();
        FakeProc idle(root, QStringLiteral("10"), QStringLiteral("idle"));
        FakeProc cwd(root, QStringLiteral("20"), QStringLiteral("bash"));
        cwd.link(QStringLiteral("cwd"), mnt + QStringLiteral("/snapshots"));
        FakeProc rootDir(root, QStringLiteral("25"), QStringLiteral("chroot"));
        rootDir.link(QStringLiteral("root"), mnt);
        FakeProc fd(root, QStringLiteral("30"), QStringLiteral("cat"));
        fd.link(QStringLiteral("fd/0"), QStringLiteral("/dev/null"));
        fd.link(QStringLiteral("fd/3"), mnt + QStringLiteral("/ids/abc/file.txt"));
        FakeProc maps(root, QStringLiteral("40"), QStringLiteral("viewer"));
        maps.write(QStringLiteral("maps"),
                   "7f00-7f01 r--p 00000000 00:01 2   /usr/lib/libc.so\n"
                   "7f01-7f02 rw-p 00000000 00:00 0 \n"
                   "7f02-7f03 r--p 00000000 00:4f 77   "
                       + mnt.toUtf8() + "/hosts/a b.pdf\n");
        FakeProc restic(root, QStringLiteral("50"), QStringLiteral("restic"));
        restic.link(QStringLiteral("cwd"), mnt);
        FakeProc similar(root, QStringLiteral("60"));
        similar.link(QStringLiteral("cwd"), mnt + QStringLiteral("x"));
        // Not processes.
        QDir(root).mkdir(QStringLiteral("self-ish"));
        QDir(root).mkdir(QStringLiteral("0"));
        QDir(root).mkdir(QStringLiteral("12a"));
        // A process without readable comm.
        FakeProc nocomm(root, QStringLiteral("70"));
        nocomm.link(QStringLiteral("cwd"), mnt);
        QFile::remove(nocomm.dir() + QStringLiteral("/comm"));

        const std::array<pid_t, 1> ignore{50};
        const auto users = processesUsing(mnt, ignore, root);
        const std::vector<ProcessUse> expected{
            {.pid = 20, .name = QStringLiteral("bash")},
            {.pid = 25, .name = QStringLiteral("chroot")},
            {.pid = 30, .name = QStringLiteral("cat")},
            {.pid = 40, .name = QStringLiteral("viewer")},
            {.pid = 70, .name = QString()},
        };
        QCOMPARE(users, expected);
    }

    void inotifyWatches()
    {
        // A file manager showing a folder of the mount holds no open file in
        // it, only an inotify watch on the mount's device (sdev 0x50 here).
        QTemporaryDir tmp;
        const QString root = tmp.path();
        FakeProc dolphin(root, QStringLiteral("80"), QStringLiteral("dolphin"));
        QDir(dolphin.dir()).mkdir(QStringLiteral("fdinfo"));
        dolphin.link(QStringLiteral("fd/14"), QStringLiteral("anon_inode:inotify"));
        dolphin.write(QStringLiteral("fdinfo/14"),
                      "pos:\t0\nflags:\t02004000\nmnt_id:\t16\nino:\t1063\n"
                      "inotify wd:2 ino:1a6f sdev:24 mask:fc6 ignored_mask:0 fhandle-bytes:8 fhandle-type:1 f_handle:6f1a\n"
                      "inotify wd:b ino:1 sdev:50 mask:fc6 ignored_mask:0 fhandle-bytes:c fhandle-type:1 f_handle:01\n");
        FakeProc other(root, QStringLiteral("81"), QStringLiteral("plasmashell"));
        QDir(other.dir()).mkdir(QStringLiteral("fdinfo"));
        other.link(QStringLiteral("fd/9"), QStringLiteral("anon_inode:inotify"));
        other.write(QStringLiteral("fdinfo/9"), "inotify wd:1 ino:1 sdev:500 mask:fc6\n"); // "sdev:50" must not match a prefix
        FakeProc noInfo(root, QStringLiteral("82"), QStringLiteral("gone"));
        noInfo.link(QStringLiteral("fd/3"), QStringLiteral("anon_inode:inotify")); // fdinfo unreadable

        const std::vector<ProcessUse> watching{{.pid = 80, .name = QStringLiteral("dolphin")}};
        QCOMPARE(processesUsing(mnt, {}, root, quint64{0x50}), watching);
        // Without a device (the unmount check), watches don't count.
        QVERIFY(processesUsing(mnt, {}, root).empty());
        QVERIFY(processesUsing(mnt, {}, root, quint64{0x51}).empty());
    }

    void realProc()
    {
        // Our own cwd is inside a temporary directory: the real /proc scan finds us.
        QTemporaryDir tmp;
        const QString old = QDir::currentPath();
        QVERIFY(QDir::setCurrent(tmp.path()));
        const auto users = processesUsing(tmp.path());
        QDir::setCurrent(old);
        QVERIFY(std::ranges::any_of(users, [](const ProcessUse &use) {
            return use.pid == ::getpid();
        }));
        QVERIFY(processesUsing(QStringLiteral("/nonexistent-dir-for-test")).empty());
    }
};

QTEST_GUILESS_MAIN(ProcScannerTest)
#include "procscanner_test.moc"
