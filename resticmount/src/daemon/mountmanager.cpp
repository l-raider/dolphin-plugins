// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mountmanager.h"

#include "messages.h"
#include "mountpoint.h"
#include "repocheck.h"
#include "resticcommand.h"
#include "resticprocess.h"
#include "statefile.h"

#include <KLocalizedString>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPointer>

#include <algorithm>
#include <array>
#include <memory>
#include <utility>

namespace resticmount
{

struct MountManager::Mount {
    quint64 id = 0;
    QString repository;
    QString mountPoint;
    ParentWindow parent;
    /// The pending Mount reply (empty once answered).
    Reply reply;
    std::unique_ptr<AuthFlow> flow;
    /// Owned through Qt (deleteLater): it may be replaced inside its own signal.
    ResticProcess *process = nullptr;
    QString resticPath;
    std::optional<Notifier::Id> progress;
    std::optional<Notifier::Id> idleWarning;
    /// The mount's filesystem device (MountEntry::device), once mounted.
    quint64 device = 0;
    bool noLock = false;
    /// --no-lock because restic can't lock where the repository is.
    bool lockUnsupported = false;
    bool canceled = false;
    /// Replies waiting for the unmount to finish.
    std::vector<Reply> unmountReplies;
    QTimer killTimer;
};

namespace
{
void answer(MountManager::Reply &reply, std::expected<QString, RequestError> result)
{
    if (reply) {
        auto r = std::exchange(reply, {});
        r(std::move(result));
    }
}

void dropProcess(ResticProcess *&process)
{
    if (process != nullptr) {
        process->disconnect();
        process->kill();
        process->deleteLater();
        process = nullptr;
    }
}
} // namespace

MountManager::MountManager(ManagerServices services, QObject *parent)
    : QObject(parent)
    , m_services(std::move(services))
    , m_idle(m_services.clock)
{
    connect(&m_services.mountTable, &MountTable::changed, this, &MountManager::onMountTableChanged);
    m_idleTimer.setSingleShot(true);
    connect(&m_idleTimer, &QTimer::timeout, this, &MountManager::checkIdle);
    m_shutdownTimer.setSingleShot(true);
    connect(&m_shutdownTimer, &QTimer::timeout, this, [this] {
        // restic didn't exit in time: force everything down.
        for (auto &[repository, m] : m_mounts) {
            if (m->process != nullptr) {
                m->process->kill();
            }
        }
    });
    applySettings();
}

MountManager::~MountManager()
{
    for (auto &[repository, m] : m_mounts) {
        dropProcess(m->process);
    }
}

void MountManager::applySettings()
{
    const Settings old = m_settings.settings;
    m_settings = m_services.loadSettings();
    const Settings &now = m_settings.settings;
    m_idle.setTimeout(now.idleTimeout);
    m_idle.setWarnBeforeUnmount(now.warnBeforeUnmount);
    // Rescheduling restarts the timer, postponing the next check: only when
    // the idle settings changed, or settings re-read often would keep idle
    // mounts mounted.
    if (!m_idleTimer.isActive() || now.idleTimeout != old.idleTimeout || now.checkInterval != old.checkInterval
        || now.warnBeforeUnmount != old.warnBeforeUnmount) {
        scheduleIdleCheck();
    }
    Q_EMIT mountsChanged(); // e.g. ShowIcon changed
}

const Settings &MountManager::settings() const
{
    return m_settings.settings;
}

void MountManager::mount(const QString &repository, const ParentWindow &parent, Reply reply)
{
    requestMount(repository, parent, false, std::move(reply));
}

void MountManager::requestMount(const QString &repository, const ParentWindow &parent, bool noLock, Reply reply)
{
    if (m_shuttingDown) {
        answer(reply, std::unexpected(RequestError::ShuttingDown));
        return;
    }
    const QString canonical = QFileInfo(repository).canonicalFilePath();
    // The plugin doesn't wait for the reply: errors the user should know
    // about are shown as notifications here.
    const auto refuse = [this, &repository, &reply](RequestError error) {
        m_services.notifier.resticError(repository, messages::requestErrorText(error));
        answer(reply, std::unexpected(error));
    };
    if (canonical.isEmpty() || isResticRepo(canonical) != RepoCheck::Repo) {
        refuse(RequestError::NotARepository);
        return;
    }
    for (const MountRecord &record : m_registry.records()) {
        if (isSameOrBelow(canonical, record.mountPoint)) {
            refuse(RequestError::InsideMount);
            return;
        }
    }
    // Re-read everything, not only what this mount needs: the idle tracker
    // must not keep older timeout/warning settings than the mount.
    applySettings();
    if (m_settings.settings.baseDirectory.isEmpty()) {
        refuse(RequestError::NoBaseDirectory);
        return;
    }
    // The kernel records a mount under its resolved path: build mount points
    // on the real base folder, or a base reached through a symlink would
    // never show up in the mount table (the mount would hang in Mounting).
    QDir().mkpath(m_settings.settings.baseDirectory);
    const QString base = QFileInfo(m_settings.settings.baseDirectory).canonicalFilePath();
    if (base.isEmpty()) {
        refuse(RequestError::MountPointFailed);
        return;
    }
    const QString mountPoint = mountPointFor(base, canonical);
    switch (m_registry.beginMount(canonical, mountPoint)) {
    case MountRegistry::BeginResult::AlreadyInProgress:
        answer(reply, std::unexpected(RequestError::AlreadyInProgress));
        return;
    case MountRegistry::BeginResult::AlreadyMounted:
        answer(reply, std::unexpected(RequestError::AlreadyMounted));
        return;
    case MountRegistry::BeginResult::Started:
        break;
    }

    auto owned = std::make_unique<Mount>();
    Mount &m = *owned;
    m.id = m_nextId++;
    m.repository = canonical;
    m.mountPoint = mountPoint;
    m.parent = parent;
    m.reply = std::move(reply);
    m.noLock = noLock || m_settings.settings.noLock;
    // restic would retry its lock for many minutes (Mounting… seems to
    // hang): mount without one right away, and say so once mounted.
    if (!m.noLock && !m_services.canLock(canonical)) {
        m.noLock = true;
        m.lockUnsupported = true;
    }
    m.killTimer.setSingleShot(true);
    m_mounts.emplace(canonical, std::move(owned));
    writeState();
    Q_EMIT mountsChanged();

    const QString repo = m.repository;
    const quint64 id = m.id;
    m.progress = m_services.notifier.mounting(repo, [this, repo, id] {
        if (Mount *mm = find(repo, id)) {
            cancelMount(*mm);
        }
    });

    auto binary = m_services.checkBinary(m_settings.settings.resticExecutable);
    if (binary) {
        continueWithBinary(m, *binary);
        return;
    }
    m_services.ui.resticBinaryError(
        binary.error(),
        [this](const QString &path) {
            return m_services.checkBinary(path);
        },
        parent,
        [this, repo, id](std::optional<ResticBinary> chosen) {
            Mount *mm = find(repo, id);
            if (mm == nullptr) {
                return;
            }
            if (!chosen) {
                finishFailed(*mm, RequestError::ResticUnusable);
                return;
            }
            m_services.saveResticExecutable(chosen->path);
            continueWithBinary(*mm, *chosen);
        });
}

void MountManager::continueWithBinary(Mount &m, const ResticBinary &binary)
{
    m.resticPath = binary.path;
    QFile config(m.repository + QStringLiteral("/config"));
    QByteArray configBytes;
    if (config.open(QIODevice::ReadOnly)) {
        configBytes = config.readAll();
    }
    m.flow = std::make_unique<AuthFlow>(walletKey(configBytes), m.repository, m_services.passwords);
    handleStep(m, m.flow->start());
}

void MountManager::handleStep(Mount &m, const AuthStep &step)
{
    switch (step.kind) {
    case AuthStep::Kind::Attempt:
        startAttempt(m, step.noPassword, step.password);
        return;
    case AuthStep::Kind::AskPassword: {
        const QString repo = m.repository;
        const quint64 id = m.id;
        m_services.ui.askPassword(
            MountUi::PasswordRequest{
                .repository = repo,
                .message = messages::passwordDialogMessage(step.reason),
                .offerRemember = step.offerRemember,
                .parent = m.parent,
            },
            [this, repo, id](std::optional<QString> password, bool remember) {
                if (Mount *mm = find(repo, id)) {
                    handleStep(*mm, mm->flow->dialogFinished(password, remember));
                }
                if (password) {
                    wipe(*password);
                }
            });
        return;
    }
    case AuthStep::Kind::Done:
        mounted(m);
        return;
    case AuthStep::Kind::Fail:
        break;
    }
    switch (step.failure) {
    case AuthStep::Failure::Canceled:
        finishFailed(m, RequestError::Canceled);
        return;
    case AuthStep::Failure::WrongPassword:
        m_services.notifier.wrongPassword(m.repository);
        finishFailed(m, RequestError::WrongPassword);
        return;
    case AuthStep::Failure::Error:
        break;
    }
    finishFailed(m, RequestError::ResticFailed);
}

void MountManager::startAttempt(Mount &m, bool noPassword, const QString &password)
{
    if (!QDir().mkpath(m.mountPoint)) {
        m_services.notifier.resticError(m.repository, messages::resticFailure(ResticExit::Failed, i18nc("@info", "Can't create the folder %1", m.mountPoint)));
        finishFailed(m, RequestError::MountPointFailed);
        return;
    }
    QFile::setPermissions(m.mountPoint, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

    dropProcess(m.process);
    m.process = new ResticProcess(this);
    const QString repo = m.repository;
    const quint64 id = m.id;
    connect(m.process, &ResticProcess::finished, this, [this, repo, id](int exitCode, bool crashed) {
        if (Mount *mm = find(repo, id)) {
            onProcessFinished(*mm, exitCode, crashed);
        }
    });
    const QStringList args = mountArguments(MountCommand{
        .repository = m.repository,
        .mountPoint = m.mountPoint,
        .noPassword = noPassword,
        .noLock = m.noLock,
    });
    m.process->start(m.resticPath,
                     args,
                     resticEnvironment(QProcessEnvironment::systemEnvironment()),
                     noPassword ? std::nullopt : std::optional<QString>{password});
}

void MountManager::onMountTableChanged()
{
    const std::vector<MountEntry> table = m_services.mountTable.entries();
    std::vector<std::pair<QString, quint64>> ready;
    for (const auto &[repository, m] : m_mounts) {
        const MountRecord *record = m_registry.findByRepository(repository);
        // A cancelled mount (Cancel, logout) waits for restic's exit, even if
        // the mount appears in the meantime: it must not count as mounted.
        if (record->state != MountState::Mounting || m->canceled || m->process == nullptr || !m->process->isRunning()) {
            continue;
        }
        const auto entry = findMount(table, m->mountPoint);
        if (entry && isFuse(*entry)) {
            ready.emplace_back(repository, m->id);
        }
    }
    for (const auto &[repository, id] : ready) {
        if (Mount *m = find(repository, id)) {
            handleStep(*m, m->flow->attemptFinished(AttemptResult::Mounted));
        }
    }
}

void MountManager::onProcessFinished(Mount &m, int exitCode, bool crashed)
{
    const MountState state = m_registry.findByRepository(m.repository)->state;
    const ResticExit exit = classifyExit(exitCode, crashed);
    const QString errorOutput = m.process->errorOutput();
    dropProcess(m.process);

    if (state == MountState::Unmounting) {
        removeMount(m);
        return;
    }
    if (state == MountState::Mounted) {
        const QString repo = m.repository;
        removeMount(m);
        m_services.notifier.unexpectedUnmount(repo);
        return;
    }

    // Mounting: restic exited before the mount appeared.
    if (m.canceled) {
        finishFailed(m, RequestError::Canceled);
        return;
    }
    if (exit == ResticExit::WrongPassword) {
        handleStep(m, m.flow->attemptFinished(AttemptResult::WrongPassword));
        return;
    }
    const QString details = messages::resticFailure(exit, errorOutput);
    if (isLockFailure(exit, errorOutput) && !m.noLock) {
        const QString repo = m.repository;
        const ParentWindow parent = m.parent;
        // The button only works while the daemon runs: the notification
        // keeps it running until it closes (at most lockOfferTimeout).
        ++m_openLockOffers;
        const auto release = [self = QPointer<MountManager>(this), done = std::make_shared<bool>(false)] {
            if (*done || !self) {
                return;
            }
            *done = true;
            --self->m_openLockOffers;
            Q_EMIT self->mountsChanged();
        };
        QTimer::singleShot(m_services.lockOfferTimeout, this, release);
        m_services.notifier.locked(
            repo,
            details,
            [this, repo, parent, release] {
                requestMount(repo, parent, true, {});
                release();
            },
            release);
    } else {
        m_services.notifier.resticError(m.repository, details);
    }
    handleStep(m, m.flow->attemptFinished(AttemptResult::OtherFailure));
}

void MountManager::mounted(Mount &m)
{
    m_registry.markMounted(m.repository);
    if (m.progress) {
        m_services.notifier.close(*m.progress);
        m.progress.reset();
    }
    m.flow.reset();
    if (const auto entry = findMount(m_services.mountTable.entries(), m.mountPoint)) {
        m.device = entry->device;
    }
    m_idle.add(m.mountPoint);
    scheduleIdleCheck();
    writeState();
    Q_EMIT mountsChanged();
    if (m.lockUnsupported) {
        m_services.notifier.mountedWithoutLock(m.repository);
    }
    if (m_settings.settings.openAfterMount) {
        m_services.opener.openFolder(m.mountPoint, m.parent.activationToken);
    }
    answer(m.reply, m.mountPoint);
}

void MountManager::cancelMount(Mount &m)
{
    m.canceled = true;
    if (m.process != nullptr && m.process->isRunning()) {
        // finished() completes the cancel.
        stopRestic(m);
        return;
    }
    // Waiting for a dialog: fail now; the dialog's answer is ignored later.
    finishFailed(m, RequestError::Canceled);
}

void MountManager::finishFailed(Mount &m, RequestError error)
{
    Reply reply = std::exchange(m.reply, {});
    removeMount(m);
    answer(reply, std::unexpected(error));
}

void MountManager::removeMount(Mount &m)
{
    if (m.progress) {
        m_services.notifier.close(*m.progress);
    }
    if (m.idleWarning) {
        m_services.notifier.close(*m.idleWarning);
    }
    dropProcess(m.process);
    cleanupMountPoint(m.mountPoint);
    m_idle.remove(m.mountPoint);
    m_registry.remove(m.repository);
    std::vector<Reply> unmountReplies = std::move(m.unmountReplies);
    const QString mountPoint = m.mountPoint;
    m_mounts.erase(m.repository); // m is gone from here on
    writeState();
    Q_EMIT mountsChanged();
    for (Reply &reply : unmountReplies) {
        answer(reply, mountPoint);
    }
    if (m_mounts.empty()) {
        Q_EMIT becameIdle();
        if (m_shuttingDown) {
            m_shutdownTimer.stop();
            Q_EMIT shutdownFinished();
        }
    }
}

void MountManager::cleanupMountPoint(const QString &mountPoint)
{
    // A dead mount (restic gone, e.g. it couldn't unmount a busy mount) must
    // be unmounted before the folder can be removed.
    if (findMount(m_services.mountTable.entries(), mountPoint)) {
        m_services.unmounter.unmount(mountPoint, true);
    }
    QDir().rmdir(mountPoint);
}

void MountManager::unmount(const QString &mountPoint, const ParentWindow &parent, Reply reply)
{
    Mount *m = findByMountPoint(mountPoint);
    if (m == nullptr || m_registry.findByMountPoint(mountPoint)->state == MountState::Mounting) {
        answer(reply, std::unexpected(RequestError::NotMounted));
        return;
    }
    if (m_registry.findByMountPoint(mountPoint)->state == MountState::Unmounting) {
        m->unmountReplies.push_back(std::move(reply));
        return;
    }
    const std::array<pid_t, 1> ignore{m->process->pid()};
    // Only what keeps the mount busy: a file manager merely showing it
    // (an inotify watch) doesn't, and Unmount from Dolphin's own menu
    // must not ask about Dolphin.
    const std::vector<ProcessUse> users = m_services.processesUsing(mountPoint, ignore, std::nullopt);
    if (users.empty()) {
        beginUnmount(*m, false, std::move(reply));
        return;
    }
    const QString repo = m->repository;
    const quint64 id = m->id;
    m_services.ui.confirmBusyUnmount(mountPoint, users, parent, [this, repo, id, reply = std::move(reply)](bool anyway) mutable {
        Mount *mm = find(repo, id);
        if (mm == nullptr || m_registry.findByRepository(repo)->state != MountState::Mounted) {
            answer(reply, std::unexpected(RequestError::NotMounted));
            return;
        }
        if (!anyway) {
            answer(reply, std::unexpected(RequestError::Canceled));
            return;
        }
        beginUnmount(*mm, true, std::move(reply));
    });
}

void MountManager::beginUnmount(Mount &m, bool lazy, Reply reply)
{
    m_registry.beginUnmount(m.mountPoint);
    if (reply) {
        m.unmountReplies.push_back(std::move(reply));
    }
    writeState();
    Q_EMIT mountsChanged();
    if (lazy) {
        // A busy mount: detach it first, or restic can't unmount and leaves a
        // dead mount behind (verified 2026-11-25).
        m_services.unmounter.unmount(m.mountPoint, true);
    }
    stopRestic(m);
}

void MountManager::stopRestic(Mount &m)
{
    // SIGINT lets restic unmount and remove its repository lock; SIGKILL
    // only if it doesn't exit within the stop timeout.
    m.process->interrupt();
    const QString repo = m.repository;
    const quint64 id = m.id;
    m.killTimer.disconnect();
    connect(&m.killTimer, &QTimer::timeout, this, [this, repo, id] {
        if (Mount *mm = find(repo, id); mm != nullptr && mm->process != nullptr) {
            mm->process->kill();
        }
    });
    m.killTimer.start(m_services.stopTimeout);
}

void MountManager::unmountAll()
{
    std::vector<QString> mountPoints;
    for (const MountRecord &record : m_registry.records()) {
        if (record.state == MountState::Mounted) {
            mountPoints.push_back(record.mountPoint);
        }
    }
    for (const QString &mountPoint : mountPoints) {
        unmount(mountPoint, {}, {});
    }
}

const std::vector<MountRecord> &MountManager::mounts() const
{
    return m_registry.records();
}

std::optional<std::chrono::seconds> MountManager::idleRemaining(const QString &mountPoint) const
{
    return m_idle.remaining(mountPoint);
}

void MountManager::keepMounted(const QString &mountPoint)
{
    m_idle.keepMounted(mountPoint);
    scheduleIdleCheck();
    if (Mount *m = findByMountPoint(mountPoint); m != nullptr && m->idleWarning) {
        m_services.notifier.close(*m->idleWarning);
        m->idleWarning.reset();
    }
    Q_EMIT mountsChanged();
}

void MountManager::setPinned(const QString &mountPoint, bool pinned)
{
    if (m_registry.setPinned(mountPoint, pinned)) {
        writeState();
        Q_EMIT mountsChanged();
    }
}

void MountManager::openMount(const QString &mountPoint, const QString &activationToken)
{
    if (findByMountPoint(mountPoint) != nullptr) {
        m_services.opener.openFolder(mountPoint, activationToken);
    }
}

void MountManager::checkIdle()
{
    const auto isPinned = [this](const QString &mountPoint) {
        return m_registry.findByMountPoint(mountPoint)->pinned;
    };
    const auto isBusy = [this](const QString &mountPoint) {
        const Mount *m = findByMountPoint(mountPoint);
        const MountState state = m_registry.findByMountPoint(mountPoint)->state;
        if (state != MountState::Mounted) {
            return true; // not ours to unmount now
        }
        // A file manager showing the mount (an inotify watch on its device)
        // counts as using it, as do open files and working directories.
        const std::array<pid_t, 1> ignore{m->process->pid()};
        const std::optional<quint64> device = m->device != 0 ? std::optional{m->device} : std::nullopt;
        return !m_services.processesUsing(mountPoint, ignore, device).empty();
    };
    for (const IdleTracker::Decision &decision : m_idle.check(isBusy, isPinned)) {
        Mount *m = findByMountPoint(decision.mountPoint);
        if (decision.action == IdleTracker::Action::Unmount) {
            beginUnmount(*m, false, {});
            continue;
        }
        const QString mountPoint = decision.mountPoint;
        m->idleWarning = m_services.notifier.idleWarning(m->repository, decision.remaining, [this, mountPoint] {
            keepMounted(mountPoint);
        });
    }
    // A warned mount that is in use again (or pinned) won't be unmounted:
    // its "Unmounting in …" notification must go.
    for (auto &[repository, m] : m_mounts) {
        if (m->idleWarning && !m_idle.isWarned(m->mountPoint)) {
            m_services.notifier.close(*m->idleWarning);
            m->idleWarning.reset();
        }
    }
    scheduleIdleCheck();
    Q_EMIT mountsChanged();
}

void MountManager::scheduleIdleCheck()
{
    std::chrono::milliseconds interval = m_settings.settings.checkInterval;
    if (const auto next = m_idle.timeUntilNextAction()) {
        interval = std::clamp(*next, minIdleCheckInterval, interval);
    }
    m_idleTimer.start(interval);
}

std::chrono::milliseconds MountManager::nextIdleCheck() const
{
    return m_idleTimer.intervalAsDuration();
}

void MountManager::cleanupLeftovers()
{
    // Only what the old state file lists: the daemon records every mount
    // there before restic starts, so a crashed daemon's leftovers are all
    // in it. Other restic mounts, even below the base folder, are the
    // user's own and are left alone.
    QStringList leftovers;
    for (const MountRecord &record : readStateFile(stateFilePath(m_services.runtimeDir))) {
        leftovers << record.mountPoint;
    }
    leftovers.removeDuplicates();
    for (const QString &mountPoint : std::as_const(leftovers)) {
        cleanupMountPoint(mountPoint);
    }
    writeState();
}

void MountManager::shutdown()
{
    m_shuttingDown = true;
    m_idleTimer.stop();
    if (m_mounts.empty()) {
        Q_EMIT shutdownFinished();
        return;
    }
    m_shutdownTimer.start(m_services.stopTimeout);
    std::vector<std::pair<QString, quint64>> all;
    for (const auto &[repository, m] : m_mounts) {
        all.emplace_back(repository, m->id);
    }
    for (const auto &[repository, id] : all) {
        // Look each one up again: handling one may have answered callbacks.
        if (Mount *m = find(repository, id)) {
            switch (m_registry.findByRepository(repository)->state) {
            case MountState::Mounting:
                m->canceled = true;
                if (m->process != nullptr && m->process->isRunning()) {
                    stopRestic(*m);
                } else {
                    finishFailed(*m, RequestError::ShuttingDown);
                }
                break;
            case MountState::Mounted:
                beginUnmount(*m, false, {});
                break;
            case MountState::Unmounting:
                break;
            }
        }
    }
}

bool MountManager::isIdle() const
{
    return m_mounts.empty() && m_openLockOffers == 0;
}

void MountManager::writeState()
{
    const QString path = stateFilePath(m_services.runtimeDir);
    if (!path.isEmpty()) {
        (void)writeStateFile(path, m_registry.records());
    }
}

MountManager::Mount *MountManager::find(const QString &repository, quint64 id)
{
    const auto it = m_mounts.find(repository);
    if (it == m_mounts.end() || it->second->id != id) {
        return nullptr;
    }
    return it->second.get();
}

MountManager::Mount *MountManager::findByMountPoint(const QString &mountPoint)
{
    const MountRecord *record = m_registry.findByMountPoint(mountPoint);
    if (record == nullptr) {
        return nullptr;
    }
    return m_mounts.at(record->repository).get();
}

} // namespace resticmount
