// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Fakes and a fixture for the daemon tests: a fake mount table backed by a
// file the fake restic writes, recording UI/notifier/opener fakes, and a
// MountManager wired to them with the real ResticProcess and FuseUnmounter
// (running tests/data/fake-restic.sh and fake-fusermount.sh).

#include "fakepasswordstore.h"
#include "mountmanager.h"
#include "mountpoint.h"
#include "resticbinary.h"
#include "statefile.h"
#include "systemservices.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include <deque>
#include <memory>

namespace resticmount::test
{

inline const QString fakeRestic = QStringLiteral(FAKE_RESTIC);
inline const QString fakeFusermount = QStringLiteral(FAKE_FUSERMOUNT);

/// A mount table read from a file the fake restic writes from another
/// process. It signals changed() on every 20 ms poll: comparing contents
/// would miss an unmount and a mount of the same point between two polls
/// (the kernel reports every change for the real /proc/self/mountinfo).
class FileMountTable final : public MountTable
{
public:
    explicit FileMountTable(QString path)
        : m_path(std::move(path))
    {
        m_timer.setInterval(20);
        QObject::connect(&m_timer, &QTimer::timeout, this, &MountTable::changed);
        m_timer.start();
    }
    [[nodiscard]] std::vector<MountEntry> entries() const override
    {
        return parseMountInfo(read());
    }
    /// Emits changed() now, even if nothing changed.
    void poke()
    {
        Q_EMIT changed();
    }

private:
    [[nodiscard]] QByteArray read() const
    {
        QFile f(m_path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
    QString m_path;
    QTimer m_timer;
};

/// Records requests; answers automatically from queues, or keeps the callback.
class FakeUi final : public MountUi
{
public:
    std::vector<PasswordRequest> passwordRequests;
    std::deque<std::optional<QString>> passwordAnswers;
    bool remember = false;
    PasswordCallback pendingPassword;

    std::vector<BinaryError> binaryErrors;
    /// Path "chosen" with Browse…; nullopt = Cancel; no value queued = keep pending.
    std::deque<std::optional<QString>> binaryAnswers;
    BinaryCallback pendingBinary;
    BinaryChecker lastChecker;

    std::vector<std::vector<ProcessUse>> busyRequests;
    std::deque<bool> busyAnswers;
    BusyCallback pendingBusy;

    void askPassword(const PasswordRequest &request, PasswordCallback callback) override
    {
        passwordRequests.push_back(request);
        if (passwordAnswers.empty()) {
            pendingPassword = std::move(callback);
            return;
        }
        // A password and a "cancelled" flag rather than a captured
        // std::optional (GCC 14 reports a false -Wmaybe-uninitialized).
        const bool cancelled = !passwordAnswers.front().has_value();
        const QString password = passwordAnswers.front().value_or(QString());
        passwordAnswers.pop_front();
        QTimer::singleShot(0, [callback = std::move(callback), cancelled, password, r = remember] {
            callback(cancelled ? std::nullopt : std::optional<QString>{password}, r);
        });
    }
    void resticBinaryError(const BinaryError &error, BinaryChecker checker, const ParentWindow &, BinaryCallback callback) override
    {
        binaryErrors.push_back(error);
        lastChecker = checker;
        if (binaryAnswers.empty()) {
            pendingBinary = std::move(callback);
            return;
        }
        const auto answer = binaryAnswers.front();
        binaryAnswers.pop_front();
        QTimer::singleShot(0, [callback = std::move(callback), checker, answer] {
            if (!answer) {
                callback(std::nullopt);
                return;
            }
            const auto result = checker(*answer);
            callback(result ? std::optional<ResticBinary>{*result} : std::nullopt);
        });
    }
    void confirmBusyUnmount(const QString &, const std::vector<ProcessUse> &users, const ParentWindow &, BusyCallback callback) override
    {
        busyRequests.push_back(users);
        if (busyAnswers.empty()) {
            pendingBusy = std::move(callback);
            return;
        }
        const bool answer = busyAnswers.front();
        busyAnswers.pop_front();
        QTimer::singleShot(0, [callback = std::move(callback), answer] {
            callback(answer);
        });
    }
};

/// Records notifications and keeps their action callbacks.
class FakeNotifier final : public Notifier
{
public:
    struct Event {
        QString kind;
        QString repository;
        QString details;
    };
    std::vector<Event> events;
    std::vector<Id> closed;
    std::map<Id, std::function<void()>> actions;
    std::function<void()> lockAction;
    std::function<void()> lockClosed;
    Id next = 1;

    [[nodiscard]] Id mounting(const QString &repository, std::function<void()> onCancel) override
    {
        events.push_back({QStringLiteral("mounting"), repository, {}});
        actions[next] = std::move(onCancel);
        return next++;
    }
    void close(Id id) override
    {
        closed.push_back(id);
    }
    void wrongPassword(const QString &repository) override
    {
        events.push_back({QStringLiteral("wrongPassword"), repository, {}});
    }
    void locked(const QString &repository, const QString &details, std::function<void()> onMountWithoutLock, std::function<void()> onClosed) override
    {
        events.push_back({QStringLiteral("locked"), repository, details});
        lockAction = std::move(onMountWithoutLock);
        lockClosed = std::move(onClosed);
    }
    void resticError(const QString &repository, const QString &details) override
    {
        events.push_back({QStringLiteral("resticError"), repository, details});
    }
    void mountedWithoutLock(const QString &repository) override
    {
        events.push_back({QStringLiteral("mountedWithoutLock"), repository, {}});
    }
    void unexpectedUnmount(const QString &repository) override
    {
        events.push_back({QStringLiteral("unexpectedUnmount"), repository, {}});
    }
    [[nodiscard]] Id idleWarning(const QString &repository, std::chrono::seconds remaining, std::function<void()> onKeepMounted) override
    {
        events.push_back({QStringLiteral("idleWarning"), repository, QString::number(remaining.count())});
        actions[next] = std::move(onKeepMounted);
        return next++;
    }
    [[nodiscard]] bool has(const QString &kind) const
    {
        return std::ranges::any_of(events, [&kind](const Event &e) {
            return e.kind == kind;
        });
    }
};

class FakeOpener final : public UrlOpener
{
public:
    QStringList opened;
    QStringList tokens;
    void openFolder(const QString &path, const QString &activationToken) override
    {
        opened << path;
        tokens << activationToken;
    }
};

/// A MountManager wired to the fakes, in a temporary directory.
class Fixture
{
public:
    QTemporaryDir tmp;
    QString ctl = tmp.filePath(QStringLiteral("ctl"));
    QString runtime = tmp.filePath(QStringLiteral("runtime"));
    QString repos = tmp.filePath(QStringLiteral("repos"));
    FileMountTable table{tmp.filePath(QStringLiteral("ctl/mountinfo"))};
    FakePasswordStore store;
    FakeUi ui;
    FakeNotifier notifier;
    FakeOpener opener;
    FuseUnmounter unmounter{fakeFusermount, std::chrono::seconds{5}};
    RawSettings raw;
    std::vector<ProcessUse> busyUsers;
    /// Processes that only watch the mount (inotify): busy for the idle
    /// check (called with a device), not for unmounting.
    std::vector<ProcessUse> watchingUsers;
    /// The watchedDevice argument of each processesUsing() call.
    std::vector<std::optional<quint64>> scannedDevices;
    QStringList savedResticPaths;
    /// What ManagerServices::canLock answers.
    bool canLock = true;
    std::chrono::steady_clock::time_point now{};
    std::chrono::milliseconds stopTimeout{3000};
    std::chrono::milliseconds lockOfferTimeout{std::chrono::minutes{10}};
    std::unique_ptr<MountManager> manager;

    Fixture()
    {
        QDir().mkpath(ctl);
        QDir().mkpath(runtime);
        QDir().mkpath(repos);
        qputenv("FAKERESTIC_CONTROL", ctl.toLocal8Bit());
        raw.openAfterMount = true;
    }

    /// Creates the manager (after the test adjusted raw settings etc.).
    MountManager &create()
    {
        manager = std::make_unique<MountManager>(services());
        return *manager;
    }

    ManagerServices services()
    {
        return ManagerServices{
            .mountTable = table,
            .passwords = store,
            .ui = ui,
            .notifier = notifier,
            .opener = opener,
            .unmounter = unmounter,
            .loadSettings =
                [this] {
                    return validateSettings(raw, runtime);
                },
            .saveResticExecutable =
                [this](const QString &path) {
                    savedResticPaths << path;
                    raw.resticExecutable = path;
                },
            .checkBinary =
                [](const QString &configured) {
                    return checkResticBinary(configured, [](const QString &) {
                        return fakeRestic;
                    });
                },
            .processesUsing =
                [this](const QString &, std::span<const pid_t>, std::optional<quint64> watchedDevice) {
                    scannedDevices.push_back(watchedDevice);
                    std::vector<ProcessUse> users = busyUsers;
                    if (watchedDevice) {
                        users.insert(users.end(), watchingUsers.begin(), watchingUsers.end());
                    }
                    return users;
                },
            .runtimeDir = runtime,
            .canLock =
                [this](const QString &) {
                    return canLock;
                },
            .clock =
                [this] {
                    return now;
                },
            .stopTimeout = stopTimeout,
            .lockOfferTimeout = lockOfferTimeout,
        };
    }

    /// A repository folder that passes isResticRepo().
    QString makeRepo(const QString &name)
    {
        const QString dir = repos + QLatin1Char('/') + name;
        QDir d;
        d.mkpath(dir + QStringLiteral("/keys"));
        d.mkpath(dir + QStringLiteral("/snapshots"));
        d.mkpath(dir + QStringLiteral("/data"));
        QFile config(dir + QStringLiteral("/config"));
        if (config.open(QIODevice::WriteOnly)) {
            config.write(QByteArray(100, 'c') + name.toUtf8());
        }
        QFile key(dir + QStringLiteral("/keys/") + QString(64, QLatin1Char('a')));
        if (key.open(QIODevice::WriteOnly)) {
            key.write("k");
        }
        return dir;
    }

    void setControl(const QString &name, const QByteArray &content = {})
    {
        QFile f(ctl + QLatin1Char('/') + name);
        if (f.open(QIODevice::WriteOnly)) {
            f.write(content);
        }
    }
    void clearControl(const QString &name)
    {
        QFile::remove(ctl + QLatin1Char('/') + name);
    }
    [[nodiscard]] QByteArray control(const QString &name) const
    {
        QFile f(ctl + QLatin1Char('/') + name);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }

    using Result = std::expected<QString, RequestError>;

    /// Starts a mount and returns a holder the reply is written into.
    std::shared_ptr<std::optional<Result>> startMount(const QString &repo, const ParentWindow &parent = {})
    {
        auto result = std::make_shared<std::optional<Result>>();
        manager->mount(repo, parent, [result](Result r) {
            *result = std::move(r);
        });
        return result;
    }
    std::shared_ptr<std::optional<Result>> startUnmount(const QString &mountPoint)
    {
        auto result = std::make_shared<std::optional<Result>>();
        manager->unmount(mountPoint, {}, [result](Result r) {
            *result = std::move(r);
        });
        return result;
    }
    /// Mounts and waits for the reply.
    Result mount(const QString &repo, const ParentWindow &parent = {})
    {
        auto result = startMount(repo, parent);
        if (!QTest::qWaitFor(
                [&] {
                    return result->has_value();
                },
                15000)) {
            return std::unexpected(RequestError::ShuttingDown);
        }
        return **result;
    }
    Result unmount(const QString &mountPoint)
    {
        auto result = startUnmount(mountPoint);
        if (!QTest::qWaitFor(
                [&] {
                    return result->has_value();
                },
                15000)) {
            return std::unexpected(RequestError::ShuttingDown);
        }
        return **result;
    }
    [[nodiscard]] bool isMountedInTable(const QString &mountPoint) const
    {
        return findMount(table.entries(), mountPoint).has_value();
    }
    [[nodiscard]] std::vector<MountRecord> stateFile() const
    {
        return readStateFile(stateFilePath(runtime));
    }
};

} // namespace resticmount::test
