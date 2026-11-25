// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "statefile.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>
#include <array>
#include <utility>

namespace resticmount
{
namespace
{
const auto keyVersion = QStringLiteral("version");
const auto keyMounts = QStringLiteral("mounts");
const auto keyMountPoint = QStringLiteral("mountPoint");
const auto keyRepository = QStringLiteral("repository");
const auto keyState = QStringLiteral("state");
const auto keyPinned = QStringLiteral("pinned");

constexpr std::array stateNames{
    std::pair{MountState::Mounting, "mounting"},
    std::pair{MountState::Mounted, "mounted"},
    std::pair{MountState::Unmounting, "unmounting"},
};

[[nodiscard]] QString stateName(MountState state)
{
    const auto *it = std::ranges::find(stateNames, state, &std::pair<MountState, const char *>::first);
    return QString::fromLatin1(it->second);
}

[[nodiscard]] std::optional<MountState> stateFromName(const QString &name)
{
    const auto *it = std::ranges::find_if(stateNames, [&name](const auto &entry) {
        return name == QLatin1String(entry.second);
    });
    if (it == stateNames.end()) {
        return std::nullopt;
    }
    return it->first;
}

[[nodiscard]] std::optional<MountRecord> recordFromJson(const QJsonValue &value)
{
    if (!value.isObject()) {
        return std::nullopt;
    }
    const QJsonObject object = value.toObject();
    const QJsonValue mountPoint = object.value(keyMountPoint);
    const QJsonValue repository = object.value(keyRepository);
    const QJsonValue pinned = object.value(keyPinned);
    const auto state = stateFromName(object.value(keyState).toString());
    if (!mountPoint.isString() || !repository.isString() || !pinned.isBool() || !state) {
        return std::nullopt;
    }
    const QString mp = mountPoint.toString();
    const QString repo = repository.toString();
    if (!QDir::isAbsolutePath(mp) || !QDir::isAbsolutePath(repo)) {
        return std::nullopt;
    }
    return MountRecord{.mountPoint = mp, .repository = repo, .state = *state, .pinned = pinned.toBool()};
}
} // namespace

QByteArray serializeState(const std::vector<MountRecord> &records)
{
    QJsonArray mounts;
    for (const MountRecord &record : records) {
        mounts.append(QJsonObject{
            {keyMountPoint, record.mountPoint},
            {keyRepository, record.repository},
            {keyState, stateName(record.state)},
            {keyPinned, record.pinned},
        });
    }
    const QJsonObject root{{keyVersion, stateFileVersion}, {keyMounts, mounts}};
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

std::optional<std::vector<MountRecord>> parseState(const QByteArray &json)
{
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        return std::nullopt;
    }
    const QJsonObject root = doc.object();
    if (root.value(keyVersion).toInt(-1) != stateFileVersion || !root.value(keyMounts).isArray()) {
        return std::nullopt;
    }
    std::vector<MountRecord> records;
    for (const QJsonValue &value : root.value(keyMounts).toArray()) {
        auto record = recordFromJson(value);
        if (!record) {
            return std::nullopt;
        }
        records.push_back(std::move(*record));
    }
    return records;
}

std::vector<MountRecord> readStateFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return parseState(file.readAll()).value_or(std::vector<MountRecord>{});
}

bool writeStateFile(const QString &path, const std::vector<MountRecord> &records)
{
    const QString dir = QFileInfo(path).absolutePath();
    if (!QDir().mkpath(dir)) {
        return false;
    }
    QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    // QSaveFile writes a temporary file in the same directory (0700), and
    // the permissions are set before it replaces the real one.
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    // QSaveFile remembers a failed write, and commit() then fails too.
    file.write(serializeState(records));
    return file.commit();
}

std::vector<MountRecord> confirmedMounts(const std::vector<MountRecord> &records, const std::vector<MountEntry> &table)
{
    std::vector<MountRecord> confirmed;
    for (const MountRecord &record : records) {
        if (record.state == MountState::Mounting) {
            continue;
        }
        const auto entry = findMount(table, record.mountPoint);
        if (entry && isFuse(*entry)) {
            confirmed.push_back(record);
        }
    }
    return confirmed;
}

} // namespace resticmount
