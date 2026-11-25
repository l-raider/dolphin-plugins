// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "traymenumodel.h"

#include <KLocalizedString>

#include <QFileInfo>

#include <algorithm>

namespace resticmount
{
namespace
{
std::vector<MountRecord> mountedOnly(const std::vector<MountRecord> &mounts)
{
    std::vector<MountRecord> out;
    std::ranges::copy_if(mounts, std::back_inserter(out), [](const MountRecord &r) {
        return r.state == MountState::Mounted;
    });
    return out;
}

std::vector<TrayItem> itemsFor(const MountRecord &record)
{
    return {
        TrayItem{.kind = TrayItem::Kind::Open, .text = i18nc("@action:inmenu", "Open restic Repository"), .mountPoint = record.mountPoint},
        TrayItem{.kind = TrayItem::Kind::Unmount, .text = i18nc("@action:inmenu", "Unmount restic Repository"), .mountPoint = record.mountPoint},
        TrayItem{.kind = TrayItem::Kind::KeepMounted, .text = i18nc("@action:inmenu", "Keep Mounted"), .mountPoint = record.mountPoint},
        TrayItem{.kind = TrayItem::Kind::Pin,
                 .text = i18nc("@action:inmenu", "Keep Mounted Until I Unmount"),
                 .mountPoint = record.mountPoint,
                 .checked = record.pinned},
    };
}

QString displayName(const MountRecord &record)
{
    return QFileInfo(record.repository).fileName();
}
} // namespace

std::vector<TrayItem> buildTrayMenu(const std::vector<MountRecord> &mounts)
{
    const std::vector<MountRecord> mounted = mountedOnly(mounts);
    std::vector<TrayItem> menu;
    if (mounted.size() == 1) {
        menu = itemsFor(mounted.front());
    } else if (mounted.size() > 1) {
        for (const MountRecord &record : mounted) {
            menu.push_back(
                TrayItem{.kind = TrayItem::Kind::Submenu, .text = displayName(record), .mountPoint = record.mountPoint, .children = itemsFor(record)});
        }
        menu.push_back(TrayItem{.kind = TrayItem::Kind::Separator});
        menu.push_back(TrayItem{.kind = TrayItem::Kind::UnmountAll, .text = i18nc("@action:inmenu", "Unmount All")});
    }
    if (!menu.empty()) {
        menu.push_back(TrayItem{.kind = TrayItem::Kind::Separator});
    }
    menu.push_back(TrayItem{.kind = TrayItem::Kind::Settings, .text = i18nc("@action:inmenu", "Settings…")});
    return menu;
}

QString trayToolTip(const std::vector<MountRecord> &mounts, const RemainingFor &remaining)
{
    QStringList lines;
    for (const MountRecord &record : mountedOnly(mounts)) {
        QString line = record.repository;
        if (record.pinned) {
            line = i18nc("@info:tooltip %1 repository", "%1 (kept mounted)", line);
        } else if (const auto left = remaining(record.mountPoint); left && *left <= tooltipCountdownLead) {
            line = i18ncp("@info:tooltip %2 repository", "%2 (unmounts in %1 second)", "%2 (unmounts in %1 seconds)", static_cast<int>(left->count()), line);
        }
        lines << line;
    }
    return lines.join(QLatin1Char('\n'));
}

std::optional<QString> singleMount(const std::vector<MountRecord> &mounts)
{
    const std::vector<MountRecord> mounted = mountedOnly(mounts);
    if (mounted.size() != 1) {
        return std::nullopt;
    }
    return mounted.front().mountPoint;
}

} // namespace resticmount
