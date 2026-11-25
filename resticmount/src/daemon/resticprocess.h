// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStringList>

#include <optional>

#include <sys/types.h>

namespace resticmount
{

/**
 * One running `restic mount`. The password (if any) is written to restic's
 * stdin, which is then closed (verified: restic reads stdin when it isn't a
 * terminal). restic gets PR_SET_PDEATHSIG(SIGTERM), so it doesn't outlive a
 * crashed daemon. Keeps the end of stderr for error messages.
 */
class ResticProcess final : public QObject
{
    Q_OBJECT
public:
    explicit ResticProcess(QObject *parent = nullptr);
    ~ResticProcess() override;
    ResticProcess(const ResticProcess &) = delete;
    ResticProcess &operator=(const ResticProcess &) = delete;
    ResticProcess(ResticProcess &&) = delete;
    ResticProcess &operator=(ResticProcess &&) = delete;

    /// Starts @p program. @p password nullopt: stdin is closed at once.
    void start(const QString &program, const QStringList &arguments, const QProcessEnvironment &environment, const std::optional<QString> &password);

    [[nodiscard]] pid_t pid() const;
    [[nodiscard]] bool isRunning() const;
    /// Asks restic to unmount and exit (SIGINT, like Ctrl-C).
    void interrupt();
    void kill();
    /// The last part of restic's stderr (at most stderrLimit bytes), trimmed.
    [[nodiscard]] QString errorOutput() const;

    static constexpr qsizetype stderrLimit = 4096;

Q_SIGNALS:
    /// restic exited (or failed to start: crashed = true, exitCode = -1).
    void finished(int exitCode, bool crashed);

private:
    QProcess m_process;
    QByteArray m_stderr;
    bool m_finishedEmitted = false;
};

/// Runs in restic's process between fork and exec: restic gets SIGTERM when
/// the daemon dies. Async-signal-safe.
void setParentDeathSignal() noexcept;

} // namespace resticmount
