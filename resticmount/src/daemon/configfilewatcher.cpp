// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "configfilewatcher.h"

#include <QDir>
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
    const auto onChange = [this] {
        rewatch();
        m_debounce.start();
    };
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, onChange);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, onChange);
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    rewatch();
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
