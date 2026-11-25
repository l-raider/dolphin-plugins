// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "systemservices.h"

#include <KIO/JobUiDelegateFactory>
#include <KIO/OpenUrlJob>
#include <KWindowSystem>

#include <QProcess>
#include <QUrl>

#include <utility>

namespace resticmount
{
FuseUnmounter::FuseUnmounter(QString program, std::chrono::milliseconds timeout)
    : m_program(std::move(program))
    , m_timeout(timeout)
{
}

bool FuseUnmounter::unmount(const QString &mountPoint, bool lazy)
{
    QProcess process;
    process.setProgram(m_program);
    process.setArguments({lazy ? QStringLiteral("-uz") : QStringLiteral("-u"), QStringLiteral("--"), mountPoint});
    process.setStandardInputFile(QProcess::nullDevice());
    process.start();
    if (!process.waitForFinished(static_cast<int>(m_timeout.count()))) {
        process.kill();
        process.waitForFinished();
        return false;
    }
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

void KioUrlOpener::openFolder(const QString &path, const QString &activationToken)
{
    auto *job = new KIO::OpenUrlJob(QUrl::fromLocalFile(path), QStringLiteral("inode/directory"));
    if (!activationToken.isEmpty()) {
        KWindowSystem::setCurrentXdgActivationToken(activationToken);
        job->setStartupId(activationToken.toUtf8());
    }
    job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, nullptr));
    job->start();
}

} // namespace resticmount
