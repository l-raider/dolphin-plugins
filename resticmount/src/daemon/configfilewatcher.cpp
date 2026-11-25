// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "configfilewatcher.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <utility>

namespace resticmount
{

ConfigFileWatcher::ConfigFileWatcher(QString path, QObject *parent)
    : QObject(parent)
    , m_path(std::move(path))
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(debounce);
    connect(&m_debounce, &QTimer::timeout, this, &ConfigFileWatcher::changed);
    // The file itself: always a change (even one its timestamps can't show).
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] {
        rewatch();
        m_state = currentState();
        m_debounce.start();
    });
    // The directory: only if our file was created, replaced, removed or written.
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] {
        rewatch();
        const FileState state = currentState();
        if (state == m_state) {
            return;
        }
        m_state = state;
        m_debounce.start();
    });
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    rewatch();
    m_state = currentState();
}

ConfigFileWatcher::FileState ConfigFileWatcher::currentState() const
{
    struct stat st {};
    if (::stat(QFile::encodeName(m_path).constData(), &st) != 0) {
        return {};
    }
    return FileState{.device = st.st_dev, .inode = st.st_ino, .size = st.st_size, .modified = st.st_mtim, .changed = st.st_ctim};
}

void ConfigFileWatcher::rewatch()
{
    const QString dir = QFileInfo(m_path).absolutePath();
    if (!m_watcher.directories().contains(dir)) {
        m_watcher.addPath(dir);
    }
    if (QFileInfo::exists(m_path) && !m_watcher.files().contains(m_path)) {
        m_watcher.addPath(m_path);
    }
}

} // namespace resticmount
