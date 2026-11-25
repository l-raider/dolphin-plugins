// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QString>

namespace resticmount::test
{

/**
 * Installs, in the test's own XDG directories, a fake file manager as the
 * default application for inode/directory: it writes the folder it was asked
 * to open into @p marker. Also writes a minimal applications.menu: KService
 * (at least 6.13) only indexes applications listed through the XDG menu, and
 * bare build environments have none. Returns false on a write error.
 */
inline bool installFakeFileManager(const QString &marker)
{
    const auto write = [](const QString &path, const QByteArray &content) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile f(path);
        return f.open(QIODevice::WriteOnly) && f.write(content) == content.size();
    };
    const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    return write(data + QStringLiteral("/applications/fakefm.desktop"),
                 "[Desktop Entry]\nType=Application\nName=Fake FM\nExec=sh -c 'echo \"$0\" > " + marker.toUtf8()
                     + "' %f\nMimeType=inode/directory;\n")
        && write(config + QStringLiteral("/mimeapps.list"), "[Default Applications]\ninode/directory=fakefm.desktop\n")
        && write(config + QStringLiteral("/menus/applications.menu"),
                 "<!DOCTYPE Menu PUBLIC \"-//freedesktop//DTD Menu 1.0//EN\"\n"
                 " \"http://www.freedesktop.org/standards/menu-spec/1.0/menu.dtd\">\n"
                 "<Menu><Name>Applications</Name><DefaultAppDirs/><DefaultDirectoryDirs/><Include><All/></Include></Menu>\n");
}

} // namespace resticmount::test
