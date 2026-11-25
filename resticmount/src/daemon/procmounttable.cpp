// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "procmounttable.h"

#include <QSocketNotifier>

#include <array>
#include <fcntl.h>
#include <unistd.h>

namespace resticmount
{

ProcMountTable::ProcMountTable(QObject *parent)
    : MountTable(parent)
    , m_fd(::open(procSelfMountInfo, O_RDONLY | O_CLOEXEC))
    // The change event is reported as an exception condition (POLLPRI).
    , m_notifier(new QSocketNotifier(m_fd.get(), QSocketNotifier::Exception, this))
{
    connect(m_notifier, &QSocketNotifier::activated, this, [this] {
        drain();
        Q_EMIT changed();
    });
    drain();
}

ProcMountTable::~ProcMountTable() = default;

std::vector<MountEntry> ProcMountTable::entries() const
{
    return readMountInfo();
}

void ProcMountTable::drain()
{
    // Reading the file to the end acknowledges the event; otherwise poll()
    // keeps reporting it.
    ::lseek(m_fd.get(), 0, SEEK_SET);
    std::array<char, 4096> buffer{};
    while (::read(m_fd.get(), buffer.data(), buffer.size()) > 0) { }
}

} // namespace resticmount
