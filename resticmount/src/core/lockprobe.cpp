// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lockprobe.h"

#include <QFile>

#include <cerrno>
#include <sys/stat.h>

namespace resticmount
{

bool chmodErrorAllowsLocking(int error) noexcept
{
    return error == EPERM || error == EACCES || error == EROFS;
}

bool resticCanLock(const QString &repository)
{
    const QByteArray config = QFile::encodeName(repository + QStringLiteral("/config"));
    struct stat st {};
    if (::stat(config.constData(), &st) != 0) {
        return true;
    }
    if (::chmod(config.constData(), st.st_mode & 07777U) == 0) {
        return true;
    }
    return chmodErrorAllowsLocking(errno);
}

} // namespace resticmount
