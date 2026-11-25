// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mountinfo.h"

#include <QFile>

#include <algorithm>
#include <ranges>

namespace resticmount
{
namespace
{
constexpr int octalEscapeLength = 4; // backslash + 3 digits

[[nodiscard]] bool isOctalDigit(char c) noexcept
{
    return c >= '0' && c <= '7';
}

/// Decodes the \ooo escapes the kernel uses for space, tab, newline and backslash.
[[nodiscard]] QString unescape(const QByteArray &field)
{
    QByteArray out;
    out.reserve(field.size());
    for (qsizetype i = 0; i < field.size(); ++i) {
        const char c = field.at(i);
        if (c == '\\' && i + octalEscapeLength <= field.size() && isOctalDigit(field.at(i + 1)) && isOctalDigit(field.at(i + 2))
            && isOctalDigit(field.at(i + 3))) {
            constexpr int base = 8;
            const int value = ((field.at(i + 1) - '0') * base + (field.at(i + 2) - '0')) * base + (field.at(i + 3) - '0');
            out.append(static_cast<char>(value));
            i += octalEscapeLength - 1;
        } else {
            out.append(c);
        }
    }
    return QFile::decodeName(out);
}

/// Field indexes before the " - " separator (see proc(5)).
constexpr qsizetype deviceField = 2;
constexpr qsizetype mountPointField = 4;
constexpr qsizetype minFieldsBeforeSeparator = 6;
} // namespace

std::vector<MountEntry> parseMountInfo(const QByteArray &text)
{
    std::vector<MountEntry> table;
    for (const QByteArray &line : text.split('\n')) {
        const QList<QByteArray> fields = line.split(' ');
        const auto separator = std::ranges::find(fields, QByteArrayLiteral("-"));
        const auto separatorIndex = std::distance(fields.begin(), separator);
        // After the separator: fstype, source, super options.
        if (separator == fields.end() || separatorIndex < minFieldsBeforeSeparator || fields.size() < separatorIndex + 3) {
            continue;
        }
        table.push_back(MountEntry{
            .mountPoint = unescape(fields.at(mountPointField)),
            .fsType = QString::fromLatin1(fields.at(separatorIndex + 1)),
            .source = unescape(fields.at(separatorIndex + 2)),
            .device = kernelDevice(fields.at(deviceField)),
        });
    }
    return table;
}

quint64 kernelDevice(const QByteArray &majorMinor)
{
    // The kernel's MKDEV(): 20 bits of minor number.
    constexpr unsigned minorBits = 20U;
    const QList<QByteArray> parts = majorMinor.split(':');
    bool majorOk = false;
    bool minorOk = false;
    const quint64 major = parts.size() == 2 ? parts.at(0).toULongLong(&majorOk) : 0;
    const quint64 minor = parts.size() == 2 ? parts.at(1).toULongLong(&minorOk) : 0;
    if (!majorOk || !minorOk) {
        return 0;
    }
    return (major << minorBits) | minor;
}

std::vector<MountEntry> readMountInfo(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    // /proc files report size 0: read until EOF.
    return parseMountInfo(file.readAll());
}

std::optional<MountEntry> findMount(const std::vector<MountEntry> &table, const QString &mountPoint)
{
    const auto reversed = table | std::views::reverse;
    const auto it = std::ranges::find(reversed, mountPoint, &MountEntry::mountPoint);
    if (it == reversed.end()) {
        return std::nullopt;
    }
    return *it;
}

bool isFuse(const MountEntry &entry)
{
    return entry.fsType == QLatin1String("fuse") || entry.fsType.startsWith(QLatin1String("fuse."));
}

bool isSameOrBelow(const QString &path, const QString &dir)
{
    if (dir.isEmpty()) {
        return false;
    }
    if (path == dir) {
        return true;
    }
    const QString prefix = dir.endsWith(QLatin1Char('/')) ? dir : dir + QLatin1Char('/');
    return path.startsWith(prefix);
}

} // namespace resticmount
