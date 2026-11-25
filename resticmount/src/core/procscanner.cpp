// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "procscanner.h"

#include "mountinfo.h"

#include <QDir>
#include <QFile>

#include <algorithm>
#include <array>
#include <climits>

#include <unistd.h>

namespace resticmount
{
namespace
{
/// readlink() as a QString; empty if it isn't a readable link.
[[nodiscard]] QString linkTarget(const QString &path)
{
    std::array<char, PATH_MAX> buffer{};
    const ssize_t n = ::readlink(QFile::encodeName(path).constData(), buffer.data(), buffer.size());
    if (n <= 0) {
        return {};
    }
    return QFile::decodeName(QByteArray(buffer.data(), static_cast<qsizetype>(n)));
}

/// The path column of a /proc/<pid>/maps line: everything after the first
/// five space-separated fields (address, perms, offset, dev, inode). The path
/// itself may contain spaces. Empty for anonymous mappings.
[[nodiscard]] QByteArray mapsPath(const QByteArray &line)
{
    constexpr int fieldsBeforePath = 5;
    qsizetype i = 0;
    for (int field = 0; field < fieldsBeforePath; ++field) {
        while (i < line.size() && line.at(i) == ' ') {
            ++i;
        }
        while (i < line.size() && line.at(i) != ' ') {
            ++i;
        }
    }
    while (i < line.size() && line.at(i) == ' ') {
        ++i;
    }
    return line.mid(i);
}

[[nodiscard]] bool mapsUse(const QString &mapsFile, const QString &dir)
{
    QFile maps(mapsFile);
    if (!maps.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QList<QByteArray> lines = maps.readAll().split('\n');
    return std::ranges::any_of(lines, [&dir](const QByteArray &line) {
        return isSameOrBelow(QFile::decodeName(mapsPath(line)), dir);
    });
}

/// Whether the inotify instance behind /proc/<pid>/fd/<fd> has a watch on
/// @p device: its fdinfo has lines "inotify wd:1 ino:1a sdev:50 mask:...".
[[nodiscard]] bool inotifyWatches(const QString &fdinfo, quint64 device)
{
    QFile info(fdinfo);
    if (!info.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray wanted = "sdev:" + QByteArray::number(device, 16);
    const QList<QByteArray> lines = info.readAll().split('\n');
    return std::ranges::any_of(lines, [&wanted](const QByteArray &line) {
        return line.startsWith("inotify ") && line.split(' ').contains(wanted);
    });
}

[[nodiscard]] bool processUses(const QString &procDir, const QString &dir, std::optional<quint64> watchedDevice)
{
    for (const auto *link : {"/cwd", "/root"}) {
        if (isSameOrBelow(linkTarget(procDir + QLatin1String(link)), dir)) {
            return true;
        }
    }
    const QDir fds(procDir + QLatin1String("/fd"));
    for (const QString &fd : fds.entryList(QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot)) {
        const QString target = linkTarget(fds.filePath(fd));
        if (isSameOrBelow(target, dir)) {
            return true;
        }
        if (watchedDevice && target == QLatin1String("anon_inode:inotify") && inotifyWatches(procDir + QLatin1String("/fdinfo/") + fd, *watchedDevice)) {
            return true;
        }
    }
    return mapsUse(procDir + QLatin1String("/maps"), dir);
}

[[nodiscard]] std::optional<pid_t> parsePid(const QString &name)
{
    // Only plain decimal numbers (toInt() would also accept a sign).
    const bool digits = !name.isEmpty() && std::ranges::all_of(name, [](QChar c) {
        return c >= QLatin1Char('0') && c <= QLatin1Char('9');
    });
    bool ok = false;
    const int pid = digits ? name.toInt(&ok) : 0;
    if (!ok || pid <= 0) {
        return std::nullopt;
    }
    return pid_t{pid};
}
} // namespace

std::vector<ProcessUse> processesUsing(const QString &dir, std::span<const pid_t> ignore, const QString &procRoot, std::optional<quint64> watchedDevice)
{
    std::vector<ProcessUse> users;
    const QDir root(procRoot);
    for (const QString &entry : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const auto pid = parsePid(entry);
        if (!pid || std::ranges::find(ignore, *pid) != ignore.end()) {
            continue;
        }
        const QString procDir = root.filePath(entry);
        if (!processUses(procDir, dir, watchedDevice)) {
            continue;
        }
        QFile comm(procDir + QLatin1String("/comm"));
        QString name;
        if (comm.open(QIODevice::ReadOnly)) {
            name = QString::fromUtf8(comm.readAll()).trimmed();
        }
        users.push_back(ProcessUse{.pid = *pid, .name = name});
    }
    std::ranges::sort(users, {}, &ProcessUse::pid);
    return users;
}

} // namespace resticmount
