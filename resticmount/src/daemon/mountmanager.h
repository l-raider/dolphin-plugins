// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "authflow.h"
#include "daemontypes.h"
#include "idletracker.h"
#include "lockprobe.h"
#include "mountregistry.h"
#include "services.h"
#include "settings.h"

#include <QObject>
#include <QTimer>

#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <span>

namespace resticmount
{

class ResticProcess;

/// Everything MountManager uses, injected so tests can replace any part.
struct ManagerServices {
    MountTable &mountTable;
    /// The flow's store (a FallbackPasswordStore over the wallet in the daemon).
    PasswordStore &passwords;
    MountUi &ui;
    Notifier &notifier;
    UrlOpener &opener;
    Unmounter &unmounter;
    /// Loads and validates the config file.
    std::function<ValidatedSettings()> loadSettings;
    /// Writes [Mount] ResticExecutable (after Browse… in the §6b dialog).
    std::function<void(const QString &path)> saveResticExecutable;
    /// checkResticBinary() with the configured value.
    std::function<std::expected<ResticBinary, BinaryError>(const QString &configured)> checkBinary;
    /// processesUsing() (the /proc root is replaced in tests). With a device,
    /// inotify watches on it count too (idle check); without, only what keeps
    /// the mount busy (unmount check).
    std::function<std::vector<ProcessUse>(const QString &dir, std::span<const pid_t> ignore, std::optional<quint64> watchedDevice)> processesUsing;
    /// $XDG_RUNTIME_DIR (for the state file).
    QString runtimeDir;
    /// resticCanLock(): false mounts with --no-lock (kio-fuse on smb://).
    std::function<bool(const QString &repository)> canLock = resticCanLock;
    IdleTracker::Clock clock = &std::chrono::steady_clock::now;
    /// How long restic gets to exit after SIGINT before it is killed.
    std::chrono::milliseconds stopTimeout{10000};
    /// How long an open "Mount without lock" offer keeps the daemon running
    /// at most (if the notification server never reports it closed).
    std::chrono::milliseconds lockOfferTimeout{std::chrono::minutes{10}};
};

/**
 * Owns the restic mounts (§1). Requests are asynchronous: the reply callback
 * runs when the mount is ready, failed or was cancelled. Writes the state
 * file (§3) after every change.
 */
class MountManager final : public QObject
{
    Q_OBJECT
public:
    /// The mount point on success.
    using Reply = std::function<void(std::expected<QString, RequestError>)>;

    explicit MountManager(ManagerServices services, QObject *parent = nullptr);
    ~MountManager() override;
    MountManager(const MountManager &) = delete;
    MountManager &operator=(const MountManager &) = delete;
    MountManager(MountManager &&) = delete;
    MountManager &operator=(MountManager &&) = delete;

    void mount(const QString &repository, const ParentWindow &parent, Reply reply);
    void unmount(const QString &mountPoint, const ParentWindow &parent, Reply reply);
    /// Tray "Unmount all": unmounts every mount (busy ones ask first).
    void unmountAll();

    [[nodiscard]] const std::vector<MountRecord> &mounts() const;
    [[nodiscard]] std::optional<std::chrono::seconds> idleRemaining(const QString &mountPoint) const;
    void keepMounted(const QString &mountPoint);
    void setPinned(const QString &mountPoint, bool pinned);
    void openMount(const QString &mountPoint, const QString &activationToken = {});

    /// Re-reads the settings (idle timeout, check interval, warnings).
    void applySettings();
    [[nodiscard]] const Settings &settings() const;

    /// At startup: unmounts the leftover mounts of an earlier daemon (those
    /// in the old state file, nothing else: other restic mounts are the
    /// user's), removes their folders and writes an empty state file.
    void cleanupLeftovers();

    /// SIGTERM/logout: unmounts everything cleanly (bounded by stopTimeout),
    /// then emits shutdownFinished(). New requests are refused.
    void shutdown();

    /// Nothing mounted, nothing in progress, and no "Mount without lock"
    /// notification waiting for a click.
    [[nodiscard]] bool isIdle() const;

    /// Runs the idle check now (the timer calls this).
    void checkIdle();

    /// When the next idle check is due (for tests).
    [[nodiscard]] std::chrono::milliseconds nextIdleCheck() const;

    /// The shortest time between two idle checks.
    static constexpr std::chrono::milliseconds minIdleCheckInterval{1000};

Q_SIGNALS:
    void mountsChanged();
    /// The last mount went away.
    void becameIdle();
    void shutdownFinished();

private:
    struct Mount;

    void continueWithBinary(Mount &m, const ResticBinary &binary);
    void handleStep(Mount &m, const AuthStep &step);
    void startAttempt(Mount &m, bool noPassword, const QString &password);
    void onProcessFinished(Mount &m, int exitCode, bool crashed);
    void onMountTableChanged();
    void mounted(Mount &m);
    void cancelMount(Mount &m);
    void finishFailed(Mount &m, RequestError error);
    void beginUnmount(Mount &m, bool lazy, Reply reply);
    /// SIGINT to restic, SIGKILL after the stop timeout.
    void stopRestic(Mount &m);
    void removeMount(Mount &m);
    void cleanupMountPoint(const QString &mountPoint);
    void writeState();
    /// Starts the idle timer for the next warning/unmount deadline, at most
    /// one check interval away.
    void scheduleIdleCheck();
    void requestMount(const QString &repository, const ParentWindow &parent, bool noLock, Reply reply);

    /// The mount for @p repository if it still is the one with @p id.
    [[nodiscard]] Mount *find(const QString &repository, quint64 id);
    [[nodiscard]] Mount *findByMountPoint(const QString &mountPoint);

    ManagerServices m_services;
    ValidatedSettings m_settings;
    MountRegistry m_registry;
    IdleTracker m_idle;
    QTimer m_idleTimer;
    QTimer m_shutdownTimer;
    std::map<QString, std::unique_ptr<Mount>> m_mounts;
    quint64 m_nextId = 1;
    /// Shown "Mount without lock" notifications (they keep the daemon alive).
    int m_openLockOffers = 0;
    bool m_shuttingDown = false;
};

} // namespace resticmount
