// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "unixfd.h"

#include <QObject>

#include <span>

class QSocketNotifier;

namespace resticmount
{

/**
 * Turns SIGTERM/SIGINT/SIGHUP into a Qt signal through a self-pipe: the
 * signal handler only writes the signal number, everything else happens in
 * the event loop. One instance per process.
 */
class UnixSignals final : public QObject
{
    Q_OBJECT
public:
    explicit UnixSignals(std::span<const int> signals, QObject *parent = nullptr);
    ~UnixSignals() override;
    UnixSignals(const UnixSignals &) = delete;
    UnixSignals &operator=(const UnixSignals &) = delete;
    UnixSignals(UnixSignals &&) = delete;
    UnixSignals &operator=(UnixSignals &&) = delete;

Q_SIGNALS:
    void received(int signal);

private:
    UniqueFd m_read;
    UniqueFd m_write;
    QSocketNotifier *m_notifier = nullptr;
};

/// The daemon's hardening (§2): not dumpable, so no core dumps with
/// passwords and no debugger attach by other processes of the user.
/// Returns false if prctl() failed.
bool makeNonDumpable();

} // namespace resticmount
