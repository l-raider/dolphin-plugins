// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "resticprocess.h"

#include "passwordstore.h"

#include <csignal>
#include <sys/prctl.h>

namespace resticmount
{

void setParentDeathSignal() noexcept
{
    ::prctl(PR_SET_PDEATHSIG, SIGTERM);
}

ResticProcess::ResticProcess(QObject *parent)
    : QObject(parent)
{
    m_process.setProcessChannelMode(QProcess::SeparateChannels);
    // restic's stdout ("Now serving the repository at ...") is not needed.
    m_process.setStandardOutputFile(QProcess::nullDevice());
    m_process.setChildProcessModifier(&setParentDeathSignal);
    connect(&m_process, &QProcess::readyReadStandardError, this, [this] {
        m_stderr += m_process.readAllStandardError();
        if (m_stderr.size() > stderrLimit) {
            m_stderr = m_stderr.right(stderrLimit);
        }
    });
    connect(&m_process, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus status) {
        m_finishedEmitted = true;
        Q_EMIT finished(exitCode, status == QProcess::CrashExit);
    });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && !m_finishedEmitted) {
            m_finishedEmitted = true;
            m_stderr = m_process.errorString().toUtf8();
            Q_EMIT finished(-1, true);
        }
    });
}

ResticProcess::~ResticProcess()
{
    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished();
    }
}

void ResticProcess::start(const QString &program, const QStringList &arguments, const QProcessEnvironment &environment, const std::optional<QString> &password)
{
    m_process.setProgram(program);
    m_process.setArguments(arguments);
    m_process.setProcessEnvironment(environment);
    m_process.start(QIODevice::ReadWrite);
    if (password) {
        QByteArray bytes = password->toUtf8();
        bytes.append('\n');
        m_process.write(bytes);
        bytes.fill('\0');
    }
    m_process.closeWriteChannel();
}

pid_t ResticProcess::pid() const
{
    return static_cast<pid_t>(m_process.processId());
}

bool ResticProcess::isRunning() const
{
    return m_process.state() != QProcess::NotRunning;
}

void ResticProcess::interrupt()
{
    if (isRunning()) {
        ::kill(pid(), SIGINT);
    }
}

void ResticProcess::kill()
{
    m_process.kill();
}

QString ResticProcess::errorOutput() const
{
    return QString::fromUtf8(m_stderr).trimmed();
}

} // namespace resticmount
