// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>

#include <sys/stat.h>

namespace resticmount
{

/**
 * Reports changes to the config file, including hand edits (§6a).
 * KConfigWatcher only sees writes made through KConfig with the Notify flag,
 * so the file and its directory are watched directly: editors often replace
 * the file (write a new one, rename), which a watch on the file alone loses.
 * Bursts of changes are reported once. Changes to other files in the
 * directory (every KDE program keeps its settings there) are not reported.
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
    /// What identifies the file's current version (all zero: missing).
    struct FileState {
        dev_t device = 0;
        ino_t inode = 0;
        off_t size = 0;
        timespec modified{};
        timespec changed{};
        friend bool operator==(const FileState &a, const FileState &b) noexcept
        {
            return a.device == b.device && a.inode == b.inode && a.size == b.size && a.modified.tv_sec == b.modified.tv_sec
                && a.modified.tv_nsec == b.modified.tv_nsec && a.changed.tv_sec == b.changed.tv_sec && a.changed.tv_nsec == b.changed.tv_nsec;
        }
    };
    [[nodiscard]] FileState currentState() const;
    void rewatch();

    QString m_path;
    FileState m_state;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
};

} // namespace resticmount
