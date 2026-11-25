// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "services.h"
#include "unixfd.h"

class QSocketNotifier;

namespace resticmount
{

/**
 * The real mount table: /proc/self/mountinfo, watched with poll() (POLLPRI),
 * which the kernel signals on every mount change, so nothing is polled on a
 * timer (§2 "Readiness").
 */
class ProcMountTable final : public MountTable
{
    Q_OBJECT
public:
    explicit ProcMountTable(QObject *parent = nullptr);
    ~ProcMountTable() override;
    ProcMountTable(const ProcMountTable &) = delete;
    ProcMountTable &operator=(const ProcMountTable &) = delete;
    ProcMountTable(ProcMountTable &&) = delete;
    ProcMountTable &operator=(ProcMountTable &&) = delete;

    [[nodiscard]] std::vector<MountEntry> entries() const override;

private:
    void drain();

    UniqueFd m_fd;
    QSocketNotifier *m_notifier = nullptr;
};

} // namespace resticmount
