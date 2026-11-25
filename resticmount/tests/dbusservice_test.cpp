// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "daemonfixture.h"
#include "dbusservice.h"
#include "fakefilemanager.h"
#include "systemservices.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThread>

using namespace resticmount;
using resticmount::test::installFakeFileManager;
using namespace resticmount::test;

namespace
{
QDBusMessage call(const QDBusConnection &client, const QString &method, const QVariantList &args)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(QString::fromLatin1(dbusServiceName),
                                                      QString::fromLatin1(dbusObjectPath),
                                                      QString::fromLatin1(dbusInterfaceName),
                                                      method);
    msg.setArguments(args);
    QDBusPendingCall pending = client.asyncCall(msg, 30000);
    (void)QTest::qWaitFor(
        [&pending] {
            return pending.isFinished();
        },
        30000);
    return pending.reply();
}
} // namespace

class DBusServiceTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void mountListUnmount()
    {
        Fixture f;
        f.raw.openAfterMount = false;
        MountManager &manager = f.create();
        DBusService service(manager);
        QDBusConnection bus = QDBusConnection::sessionBus();
        QVERIFY(bus.registerObject(QString::fromLatin1(dbusObjectPath), &service, QDBusConnection::ExportAllSlots));
        QVERIFY(bus.registerService(QString::fromLatin1(dbusServiceName)));
        const QDBusConnection client = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("client"));

        const QString repo = f.makeRepo(QStringLiteral("viadbus"));
        QDBusMessage reply = call(client, QStringLiteral("Mount"), {repo, QStringLiteral("handle"), QStringLiteral("token")});
        QCOMPARE(reply.type(), QDBusMessage::ReplyMessage);
        const QString mountPoint = reply.arguments().at(0).toString();
        QCOMPARE(mountPoint, mountPointFor(runtimeDirectory(f.runtime), repo));

        reply = call(client, QStringLiteral("ListMounts"), {});
        const QVariantMap mounts = qdbus_cast<QVariantMap>(reply.arguments().at(0));
        QCOMPARE(mounts.value(mountPoint).toString(), repo);

        reply = call(client, QStringLiteral("Mount"), {repo, QString(), QString()});
        QCOMPARE(reply.type(), QDBusMessage::ErrorMessage);
        QCOMPARE(reply.errorName(), QStringLiteral("org.kde.DolphinResticMount.Error.AlreadyMounted"));
        QVERIFY(!reply.errorMessage().isEmpty());
        QVERIFY(reply.errorMessage() != reply.errorName());

        reply = call(client, QStringLiteral("Unmount"), {mountPoint, QString(), QString()});
        QCOMPARE(reply.type(), QDBusMessage::ReplyMessage);
        QVERIFY(manager.mounts().empty());

        reply = call(client, QStringLiteral("Unmount"), {mountPoint, QString(), QString()});
        QCOMPARE(reply.errorName(), QStringLiteral("org.kde.DolphinResticMount.Error.NotMounted"));
        QDBusConnection::disconnectFromBus(QStringLiteral("client"));
    }

    void releaseNameWhenIdle()
    {
        QDBusConnection bus = QDBusConnection::sessionBus();
        QVERIFY(bus.registerService(QString::fromLatin1(dbusServiceName)));
        QVERIFY(releaseServiceName(bus, [] {
            return true;
        }));
        QVERIFY(!bus.interface()->isServiceRegistered(QString::fromLatin1(dbusServiceName)).value());
    }

    void nameTakenWhileQuitting()
    {
        // A queued call made the daemon busy, but a new daemon already took
        // the name: keep running anyway (its mount must be served).
        QDBusConnection bus = QDBusConnection::sessionBus();
        QVERIFY(bus.registerService(QString::fromLatin1(dbusServiceName)));
        QDBusConnection other = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("newdaemon"));
        bool idle = true;
        QMetaObject::invokeMethod(
            qApp,
            [&idle, &other] {
                idle = false;
                (void)other.registerService(QString::fromLatin1(dbusServiceName));
            },
            Qt::QueuedConnection);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("is taken")));
        QVERIFY(!releaseServiceName(bus, [&idle] {
            return idle;
        }));
        QVERIFY(other.unregisterService(QString::fromLatin1(dbusServiceName)));
        QDBusConnection::disconnectFromBus(QStringLiteral("newdaemon"));
    }

    void callArrivingWhileQuittingIsHandled()
    {
        // A Mount already on its way when the idle daemon gives up its name:
        // it must be handled, and the daemon must stay (review finding).
        Fixture f;
        f.raw.openAfterMount = false;
        MountManager &manager = f.create();
        DBusService service(manager);
        QDBusConnection bus = QDBusConnection::sessionBus();
        QVERIFY(bus.registerObject(QString::fromLatin1(dbusObjectPath), &service, QDBusConnection::ExportAllSlots));
        QVERIFY(bus.registerService(QString::fromLatin1(dbusServiceName)));
        const QDBusConnection client = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("late"));
        const QString repo = f.makeRepo(QStringLiteral("late"));

        QDBusMessage msg = QDBusMessage::createMethodCall(QString::fromLatin1(dbusServiceName),
                                                          QString::fromLatin1(dbusObjectPath),
                                                          QString::fromLatin1(dbusInterfaceName),
                                                          QStringLiteral("Mount"));
        msg.setArguments({repo, QString(), QString()});
        QDBusPendingCall pending = client.asyncCall(msg, 30000);
        // The call reaches this process while it isn't handling events yet.
        QThread::msleep(500);
        QVERIFY(manager.isIdle());
        QVERIFY(!releaseServiceName(bus, [&manager] {
            return manager.isIdle();
        }));
        QVERIFY(!manager.isIdle());
        QVERIFY(bus.interface()->isServiceRegistered(QString::fromLatin1(dbusServiceName)).value());
        QVERIFY(QTest::qWaitFor(
            [&pending] {
                return pending.isFinished();
            },
            30000));
        QCOMPARE(pending.reply().type(), QDBusMessage::ReplyMessage);

        QVERIFY(QTest::qWaitFor(
            [&manager] {
                return !manager.mounts().empty() && manager.mounts()[0].state == MountState::Mounted;
            },
            10000));
        manager.unmountAll();
        QVERIFY(QTest::qWaitFor(
            [&manager] {
                return manager.isIdle();
            },
            10000));
        bus.unregisterObject(QString::fromLatin1(dbusObjectPath));
        QDBusConnection::disconnectFromBus(QStringLiteral("late"));
    }

    void kioOpenerLaunchesTheFileManager()
    {
        // A fake file manager for inode/directory that records its argument.
        const QString marker = QDir::temp().filePath(QStringLiteral("opened-%1").arg(QCoreApplication::applicationPid()));
        QFile::remove(marker);
        QVERIFY(installFakeFileManager(marker));

        KioUrlOpener opener;
        opener.openFolder(QDir::tempPath(), QStringLiteral("activation-token"));
        // Wait for the content, not the file: the shell creates the file
        // before echo writes into it.
        QString opened;
        QVERIFY(QTest::qWaitFor(
            [&marker, &opened] {
                QFile out(marker);
                opened = out.open(QIODevice::ReadOnly) ? QString::fromUtf8(out.readAll()).trimmed() : QString();
                return !opened.isEmpty();
            },
            20000));
        QCOMPARE(opened, QDir::tempPath());
        QFile::remove(marker);
        opener.openFolder(QDir::tempPath(), QString()); // no token
    }
};

QTEST_MAIN(DBusServiceTest)
#include "dbusservice_test.moc"
