// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mountregistry.h"

#include <algorithm>

namespace resticmount
{

MountRegistry::BeginResult MountRegistry::beginMount(const QString &repository, const QString &mountPoint)
{
    if (const MountRecord *existing = findByRepository(repository)) {
        return existing->state == MountState::Mounting ? BeginResult::AlreadyInProgress : BeginResult::AlreadyMounted;
    }
    m_records.push_back(MountRecord{.mountPoint = mountPoint, .repository = repository, .state = MountState::Mounting, .pinned = false});
    return BeginResult::Started;
}

bool MountRegistry::markMounted(const QString &repository)
{
    const auto it = std::ranges::find(m_records, repository, &MountRecord::repository);
    if (it == m_records.end() || it->state != MountState::Mounting) {
        return false;
    }
    it->state = MountState::Mounted;
    return true;
}

bool MountRegistry::beginUnmount(const QString &mountPoint)
{
    MountRecord *record = byMountPoint(mountPoint);
    if (record == nullptr || record->state != MountState::Mounted) {
        return false;
    }
    record->state = MountState::Unmounting;
    return true;
}

bool MountRegistry::cancelUnmount(const QString &mountPoint)
{
    MountRecord *record = byMountPoint(mountPoint);
    if (record == nullptr || record->state != MountState::Unmounting) {
        return false;
    }
    record->state = MountState::Mounted;
    return true;
}

bool MountRegistry::remove(const QString &repository)
{
    return std::erase_if(m_records,
                         [&repository](const MountRecord &record) {
                             return record.repository == repository;
                         })
        > 0;
}

bool MountRegistry::setPinned(const QString &mountPoint, bool pinned)
{
    MountRecord *record = byMountPoint(mountPoint);
    if (record == nullptr) {
        return false;
    }
    record->pinned = pinned;
    return true;
}

const MountRecord *MountRegistry::findByRepository(const QString &repository) const
{
    const auto it = std::ranges::find(m_records, repository, &MountRecord::repository);
    return it == m_records.end() ? nullptr : &*it;
}

const MountRecord *MountRegistry::findByMountPoint(const QString &mountPoint) const
{
    const auto it = std::ranges::find(m_records, mountPoint, &MountRecord::mountPoint);
    return it == m_records.end() ? nullptr : &*it;
}

const std::vector<MountRecord> &MountRegistry::records() const noexcept
{
    return m_records;
}

bool MountRegistry::isEmpty() const noexcept
{
    return m_records.empty();
}

MountRecord *MountRegistry::byMountPoint(const QString &mountPoint)
{
    const auto it = std::ranges::find(m_records, mountPoint, &MountRecord::mountPoint);
    return it == m_records.end() ? nullptr : &*it;
}

} // namespace resticmount
