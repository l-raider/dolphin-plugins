// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "knotifier.h"

#include <QDBusConnection>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QStandardPaths>
#include <QTest>

#include <functional>

using namespace resticmount;
using namespace std::chrono_literals;

/// A notification server (org.freedesktop.Notifications) that records what
/// KNotification sends and can "click" actions.
class FakeNotificationServer final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")
public:
    struct Shown {
        uint id = 0;
        QString summary;
        QString body;
        QStringList actions;
    };
    std::vector<Shown> shown;
    QList<uint> closed;

    void click(uint id, const QString &label)
    {
        const auto it = std::ranges::find(shown, id, &Shown::id);
        for (qsizetype i = 0; i + 1 < it->actions.size(); i += 2) {
            if (it->actions.at(i + 1) == label) {
                Q_EMIT ActionInvoked(id, it->actions.at(i));
                return;
            }
        }
        QFAIL("no such action");
    }

public Q_SLOTS:
    uint Notify(const QString &, uint, const QString &, const QString &summary, const QString &body, const QStringList &actions, const QVariantMap &, int)
    {
        const uint id = static_cast<uint>(shown.size()) + 1;
        shown.push_back({.id = id, .summary = summary, .body = body, .actions = actions});
        return id;
    }
    void CloseNotification(uint id)
    {
        closed << id;
        Q_EMIT NotificationClosed(id, 3);
    }
    /// The server lets a notification expire (as Plasma does).
    void expire(uint id)
    {
        Q_EMIT NotificationClosed(id, 1);
    }
    QStringList GetCapabilities()
    {
        return {QStringLiteral("actions"), QStringLiteral("body"), QStringLiteral("body-markup"), QStringLiteral("persistence")};
    }
    QString GetServerInformation(QString &vendor, QString &version, QString &specVersion)
    {
        vendor = QStringLiteral("test");
        version = QStringLiteral("1");
        specVersion = QStringLiteral("1.2");
        return QStringLiteral("fake");
    }

Q_SIGNALS:
    void NotificationClosed(uint id, uint reason);
    void ActionInvoked(uint id, const QString &actionKey);
};

namespace
{
/**
 * Sends a server signal (an action click, a "closed") until the client has
 * reacted. Under load the first one can arrive before KNotification has
 * processed the reply to Notify, which tells it the notification's id, and
 * is then ignored; a real server never answers that fast. Repeats at most
 * every 300 ms, so callbacks are counted with ">= 1".
 */
bool sendUntil(const std::function<void()> &send, const std::function<bool()> &done)
{
    QElapsedTimer sinceLast;
    return QTest::qWaitFor(
        [&] {
            if (done()) {
                return true;
            }
            if (!sinceLast.isValid() || sinceLast.elapsed() >= 300) {
                send();
                sinceLast.start();
            }
            return false;
        },
        15000);
}
} // namespace

class KNotifierTest : public QObject
{
    Q_OBJECT

    FakeNotificationServer m_server;

private Q_SLOTS:
    void initTestCase()
    {
        // Our notifyrc, where KNotification looks for it.
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/knotifications6");
        QVERIFY(QDir().mkpath(dir));
        QFile::remove(dir + QStringLiteral("/dolphin-restic-mount.notifyrc"));
        QVERIFY(QFile::copy(QStringLiteral(NOTIFYRC), dir + QStringLiteral("/dolphin-restic-mount.notifyrc")));
        QDBusConnection bus = QDBusConnection::sessionBus();
        QVERIFY(bus.registerObject(QStringLiteral("/org/freedesktop/Notifications"), &m_server, QDBusConnection::ExportAllContents));
        QVERIFY(bus.registerService(QStringLiteral("org.freedesktop.Notifications")));
    }

    void plainEvents()
    {
        KNotifier notifier;
        const size_t before = m_server.shown.size();
        notifier.wrongPassword(QStringLiteral("/r/a"));
        notifier.resticError(QStringLiteral("/r/b"), QStringLiteral("Fatal: damaged"));
        notifier.unexpectedUnmount(QStringLiteral("/r/c"));
        notifier.mountedWithoutLock(QStringLiteral("/r/d"));
        QVERIFY(QTest::qWaitFor([&] {
            return m_server.shown.size() == before + 4;
        }));
        QVERIFY(m_server.shown[before].body.contains(QStringLiteral("/r/a")));
        QVERIFY(m_server.shown[before + 1].body.contains(QStringLiteral("Fatal: damaged")));
        QVERIFY(m_server.shown[before + 2].body.contains(QStringLiteral("/r/c")));
        QCOMPARE(m_server.shown[before + 3].summary, QStringLiteral("Mounted without Lock"));
        QVERIFY(m_server.shown[before + 3].body.contains(QStringLiteral("/r/d")));
    }

    void mountingCancelAndClose()
    {
        KNotifier notifier;
        int canceled = 0;
        const size_t before = m_server.shown.size();
        const Notifier::Id id = notifier.mounting(QStringLiteral("/r/m"), [&canceled] {
            ++canceled;
        });
        QVERIFY(QTest::qWaitFor([&] {
            return m_server.shown.size() == before + 1;
        }));
        const uint serverId = m_server.shown.back().id;
        QVERIFY(sendUntil(
            [&] {
                m_server.click(serverId, QStringLiteral("Cancel"));
            },
            [&canceled] {
                return canceled >= 1;
            }));
        notifier.close(id);
        QVERIFY(QTest::qWaitFor([&] {
            return m_server.closed.contains(serverId);
        }));
        notifier.close(id); // already closed: ignored
        notifier.close(12345);
    }

    void dismissedByTheUser()
    {
        // The user closes "Mounting…" in Plasma: the daemon forgets it and
        // doesn't close it again later.
        KNotifier notifier;
        const size_t before = m_server.shown.size();
        const Notifier::Id id = notifier.mounting(QStringLiteral("/r/d"), [] { });
        QVERIFY(QTest::qWaitFor([&] {
            return m_server.shown.size() == before + 1;
        }));
        const uint serverId = m_server.shown.back().id;
        QVERIFY(notifier.isShown(id));
        QVERIFY(sendUntil(
            [&] {
                Q_EMIT m_server.NotificationClosed(serverId, 2); // dismissed by the user
            },
            [&] {
                return !notifier.isShown(id);
            }));
        const auto closedBefore = m_server.closed.size();
        notifier.close(id);
        QTest::qWait(200);
        QCOMPARE(m_server.closed.size(), closedBefore);
    }

    void lockedAction()
    {
        KNotifier notifier;
        int clicked = 0;
        int closed = 0;
        const size_t before = m_server.shown.size();
        notifier.locked(
            QStringLiteral("/r/l"),
            QStringLiteral("already locked"),
            [&clicked] {
                ++clicked;
            },
            [&closed] {
                ++closed;
            });
        QVERIFY(QTest::qWaitFor([&] {
            return m_server.shown.size() == before + 1;
        }));
        const uint serverId = m_server.shown.back().id;
        QVERIFY(sendUntil(
            [&] {
                m_server.click(serverId, QStringLiteral("Mount without Lock"));
            },
            [&clicked] {
                return clicked >= 1;
            }));
        // The server lets it expire: reported, so the daemon can quit.
        QVERIFY(sendUntil(
            [&] {
                m_server.expire(serverId);
            },
            [&closed] {
                return closed >= 1;
            }));
    }

    void idleWarningKeep()
    {
        int kept = 0;
        uint serverId = 0;
        {
            KNotifier notifier;
            const size_t before = m_server.shown.size();
            (void)notifier.idleWarning(QStringLiteral("/r/i"), 60s, [&kept] {
                ++kept;
            });
            QVERIFY(QTest::qWaitFor([&] {
                return m_server.shown.size() == before + 1;
            }));
            serverId = m_server.shown.back().id;
            QVERIFY(m_server.shown.back().body.contains(QStringLiteral("60")));
            QVERIFY(sendUntil(
                [&] {
                    m_server.click(serverId, QStringLiteral("Keep Mounted"));
                },
                [&kept] {
                    return kept >= 1;
                }));
            // Still open when the notifier goes away: closed then.
        }
        QVERIFY(QTest::qWaitFor([&] {
            return m_server.closed.contains(serverId);
        }));
    }
};

QTEST_MAIN(KNotifierTest)
#include "knotifier_test.moc"
