// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mountpoint.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace resticmount
{

QString runtimeDirectory(const QString &runtimeDir)
{
    if (runtimeDir.isEmpty()) {
        return {};
    }
    return QDir::cleanPath(runtimeDir + QLatin1Char('/') + QLatin1String(runtimeSubdir));
}

QString stateFilePath(const QString &runtimeDir)
{
    const QString dir = runtimeDirectory(runtimeDir);
    return dir.isEmpty() ? QString() : dir + QLatin1String("/mounts.json");
}

QString sanitizeFolderName(const QString &name)
{
    QString out;
    out.reserve(name.size());
    for (const QChar c : name) {
        const bool control = c.category() == QChar::Other_Control;
        out.append((control || c == QLatin1Char('/')) ? QLatin1Char('_') : c);
    }
    if (out.startsWith(QLatin1Char('.'))) {
        out.replace(0, 1, QLatin1Char('_'));
    }
    if (out.size() > maxFolderNameLength) {
        qsizetype cut = maxFolderNameLength;
        if (out.at(cut - 1).isHighSurrogate()) {
            --cut;
        }
        out.truncate(cut);
    }
    return out.isEmpty() ? QStringLiteral("repository") : out;
}

QString pathHash(const QString &canonicalRepoPath)
{
    const QByteArray hash = QCryptographicHash::hash(QFile::encodeName(canonicalRepoPath), QCryptographicHash::Sha256).toHex();
    return QString::fromLatin1(hash.left(pathHashLength));
}

QString mountPointFor(const QString &baseDir, const QString &canonicalRepoPath)
{
    const QString name = sanitizeFolderName(QFileInfo(canonicalRepoPath).fileName());
    return QDir::cleanPath(baseDir) + QLatin1Char('/') + name + QLatin1Char('-') + pathHash(canonicalRepoPath);
}

QString walletKey(const QByteArray &configBytes)
{
    return QString::fromLatin1(QCryptographicHash::hash(configBytes, QCryptographicHash::Sha256).toHex());
}

} // namespace resticmount
