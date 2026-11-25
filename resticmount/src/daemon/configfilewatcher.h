// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>

namespace resticmount
{

/**
 * Reports changes to the config file, including hand edits (§6a).
 * KConfigWatcher only sees writes made through KConfig with the Notify flag,
 * so the file and its directory are watched directly: editors often replace
 * the file (write a new one, rename), which a watch on the file alone loses.
 * Bursts of changes are reported once.
 */
class ConfigFileWatcher final : public QObject
{
    Q_OBJECT
public:
    static constexpr std::chrono::milliseconds debounce{200};

    explicit ConfigFileWatcher(QString path, QObject *parent = nullptr);

Q_SIGNALS:
    void changed();

private:
    void rewatch();

    QString m_path;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
};

} // namespace resticmount
