// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "daemonfixture.h"
#include "dbusservice.h"
#include "systemservices.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QStandardPaths>

using namespace resticmount;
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

    void kioOpenerLaunchesTheFileManager()
    {
        // A fake file manager for inode/directory that records its argument.
        const QString marker = QDir::temp().filePath(QStringLiteral("opened-%1").arg(QCoreApplication::applicationPid()));
        QFile::remove(marker);
        const QString apps = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/applications");
        QVERIFY(QDir().mkpath(apps));
        QFile desktop(apps + QStringLiteral("/fakefm.desktop"));
        QVERIFY(desktop.open(QIODevice::WriteOnly));
        desktop.write("[Desktop Entry]\nType=Application\nName=Fake FM\nExec=sh -c 'echo \"$0\" > " + marker.toUtf8() + "' %f\nMimeType=inode/directory;\n");
        desktop.close();
        QFile mimeapps(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/mimeapps.list"));
        QVERIFY(mimeapps.open(QIODevice::WriteOnly));
        mimeapps.write("[Default Applications]\ninode/directory=fakefm.desktop\n");
        mimeapps.close();

        KioUrlOpener opener;
        opener.openFolder(QDir::tempPath(), QStringLiteral("activation-token"));
        QVERIFY(QTest::qWaitFor(
            [&marker] {
                return QFile::exists(marker);
            },
            20000));
        QFile out(marker);
        QVERIFY(out.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(out.readAll()).trimmed(), QDir::tempPath());
        QFile::remove(marker);
        opener.openFolder(QDir::tempPath(), QString()); // no token
    }
};

QTEST_MAIN(DBusServiceTest)
#include "dbusservice_test.moc"
