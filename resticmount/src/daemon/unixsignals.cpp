// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "unixsignals.h"

#include <QSocketNotifier>

#include <array>
#include <atomic>
#include <csignal>
#include <fcntl.h>
#include <sys/prctl.h>
#include <unistd.h>

namespace resticmount
{
namespace
{
// The write end of the self-pipe, for the signal handler (I.2: the only
// non-const global, required by the C signal API).
std::atomic<int> g_signalWriteFd{-1}; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

extern "C" void onSignal(int signal)
{
    const int saved = errno;
    const auto byte = static_cast<unsigned char>(signal);
    // Async-signal-safe; a full pipe just drops the duplicate, so the
    // result needs no handling.
    [[maybe_unused]] const ssize_t written = ::write(g_signalWriteFd.load(), &byte, 1);
    errno = saved;
}
} // namespace

UnixSignals::UnixSignals(std::span<const int> signals, QObject *parent)
    : QObject(parent)
{
    std::array<int, 2> fds{-1, -1};
    if (::pipe2(fds.data(), O_CLOEXEC | O_NONBLOCK) == 0) {
        const auto [readEnd, writeEnd] = fds;
        m_read.reset(readEnd);
        m_write.reset(writeEnd);
    }
    g_signalWriteFd.store(m_write.get());
    m_notifier = new QSocketNotifier(m_read.get(), QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, [this] {
        unsigned char byte = 0;
        while (::read(m_read.get(), &byte, 1) == 1) {
            Q_EMIT received(byte);
        }
    });
    for (const int sig : signals) {
        struct sigaction action{};
        action.sa_handler = onSignal;
        sigemptyset(&action.sa_mask);
        action.sa_flags = SA_RESTART;
        ::sigaction(sig, &action, nullptr);
    }
}

UnixSignals::~UnixSignals()
{
    g_signalWriteFd.store(-1);
}

bool makeNonDumpable()
{
    return ::prctl(PR_SET_DUMPABLE, 0, 0, 0, 0) == 0;
}

} // namespace resticmount
