// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "daemonfixture.h"
#include "traycontroller.h"
#include "traymenumodel.h"

#include <KStatusNotifierItem>

#include <QApplication>
#include <QDBusConnection>
#include <QMenu>
#include <QSignalSpy>

using namespace resticmount;
using namespace resticmount::test;
using namespace std::chrono_literals;
using Kind = TrayItem::Kind;

/// A minimal org.kde.StatusNotifierWatcher, so KStatusNotifierItem registers
/// over the private test bus like it does with Plasma's system tray.
class FakeWatcher final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierWatcher")
    Q_PROPERTY(bool IsStatusNotifierHostRegistered READ isHostRegistered)
    Q_PROPERTY(int ProtocolVersion READ protocolVersion)
    Q_PROPERTY(QStringList RegisteredStatusNotifierItems READ items)
public:
    QStringList registered;
    [[nodiscard]] bool isHostRegistered() const
    {
        return true;
    }
    [[nodiscard]] int protocolVersion() const
    {
        return 0;
    }
    [[nodiscard]] QStringList items() const
    {
        return registered;
    }
public Q_SLOTS:
    void RegisterStatusNotifierItem(const QString &service)
    {
        registered << service;
        Q_EMIT StatusNotifierItemRegistered(service);
    }
    void RegisterStatusNotifierHost(const QString &)
    {
    }
Q_SIGNALS:
    void StatusNotifierItemRegistered(const QString &service);
    void StatusNotifierItemUnregistered(const QString &service);
    void StatusNotifierHostRegistered();
};

namespace
{
MountRecord rec(const QString &name, MountState state = MountState::Mounted, bool pinned = false)
{
    return MountRecord{.mountPoint = QStringLiteral("/m/") + name, .repository = QStringLiteral("/r/") + name, .state = state, .pinned = pinned};
}

QAction *actionWithText(QMenu *menu, const QString &text)
{
    for (QAction *a : menu->actions()) {
        if (a->text() == text) {
            return a;
        }
    }
    return nullptr;
}
} // namespace

class TrayTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void modelEmpty()
    {
        const auto menu = buildTrayMenu({rec(QStringLiteral("a"), MountState::Mounting)});
        QCOMPARE(menu.size(), 1u);
        QCOMPARE(menu[0].kind, Kind::Settings);
        QVERIFY(!singleMount({}));
        QVERIFY(trayToolTip({}, {}).isEmpty());
    }

    void modelSingle()
    {
        const auto menu = buildTrayMenu({rec(QStringLiteral("a"), MountState::Mounted, true), rec(QStringLiteral("b"), MountState::Unmounting)});
        // No one-shot "Keep Mounted" (it did nothing visible); the idle
        // warning notification has that button.
        QCOMPARE(menu.size(), 5u);
        QCOMPARE(menu[0].kind, Kind::Open);
        QCOMPARE(menu[1].kind, Kind::Unmount);
        QCOMPARE(menu[2].kind, Kind::Pin);
        QVERIFY(menu[2].checked);
        QCOMPARE(menu[2].mountPoint, QStringLiteral("/m/a"));
        QCOMPARE(menu[3].kind, Kind::Separator);
        QCOMPARE(menu[4].kind, Kind::Settings);
        QCOMPARE(singleMount({rec(QStringLiteral("a"))}), std::optional{QStringLiteral("/m/a")});
    }

    void modelSeveral()
    {
        const auto menu = buildTrayMenu({rec(QStringLiteral("a")), rec(QStringLiteral("b"))});
        QCOMPARE(menu.size(), 6u); // a, b, separator, Unmount All, separator, Settings
        QCOMPARE(menu[0].kind, Kind::Submenu);
        QCOMPARE(menu[0].text, QStringLiteral("a"));
        QCOMPARE(menu[0].children.size(), 3u);
        QCOMPARE(menu[1].kind, Kind::Submenu);
        QCOMPARE(menu[2].kind, Kind::Separator);
        QCOMPARE(menu[3].kind, Kind::UnmountAll);
        QCOMPARE(menu[5].kind, Kind::Settings);
        QVERIFY(!singleMount({rec(QStringLiteral("a")), rec(QStringLiteral("b"))}));
    }

    void tooltip()
    {
        const auto remaining = [](const QString &mp) -> std::optional<std::chrono::seconds> {
            if (mp == QLatin1String("/m/soon")) {
                return 90s;
            }
            if (mp == QLatin1String("/m/later")) {
                return 20min;
            }
            return std::nullopt;
        };
        const QString tip = trayToolTip(
            {rec(QStringLiteral("soon")), rec(QStringLiteral("later")), rec(QStringLiteral("pin"), MountState::Mounted, true), rec(QStringLiteral("never"))},
            remaining);
        const QStringList lines = tip.split(QLatin1Char('\n'));
        QCOMPARE(lines.size(), 4);
        QVERIFY(lines[0].contains(QStringLiteral("90")));
        QCOMPARE(lines[1], QStringLiteral("/r/later"));
        QVERIFY(lines[2].startsWith(QStringLiteral("/r/pin")) && lines[2] != QStringLiteral("/r/pin"));
        QCOMPARE(lines[3], QStringLiteral("/r/never"));
    }

    void controller()
    {
        FakeWatcher watcher;
        QDBusConnection bus = QDBusConnection::sessionBus();
        QVERIFY(bus.registerObject(QStringLiteral("/StatusNotifierWatcher"), &watcher, QDBusConnection::ExportAllContents));
        QVERIFY(bus.registerService(QStringLiteral("org.kde.StatusNotifierWatcher")));

        Fixture f;
        f.raw.openAfterMount = false;
        MountManager &manager = f.create();
        TrayController tray(manager);
        QSignalSpy settings(&tray, &TrayController::settingsRequested);
        QVERIFY(!tray.item()); // nothing mounted: no icon

        const auto a = f.mount(f.makeRepo(QStringLiteral("alpha")));
        QVERIFY(a);
        QVERIFY(tray.item());
        QVERIFY(QTest::qWaitFor([&watcher] {
            return !watcher.registered.isEmpty();
        }));
        QVERIFY(tray.item()->toolTipSubTitle().contains(QStringLiteral("alpha")));
        QMenu *menu = tray.item()->contextMenu();

        // Left-click with one mount opens it.
        Q_EMIT tray.item()->activateRequested(true, QPoint());
        QCOMPARE(f.opener.opened, QStringList{*a});
        actionWithText(menu, QStringLiteral("Open restic Repository"))->trigger();
        QCOMPARE(f.opener.opened.size(), 2);
        QVERIFY(!actionWithText(menu, QStringLiteral("Keep Mounted")));
        actionWithText(menu, QStringLiteral("Keep Mounted Until I Unmount"))->trigger();
        QVERIFY(manager.mounts()[0].pinned);
        menu = tray.item()->contextMenu();
        actionWithText(menu, QStringLiteral("Settings…"))->trigger();
        QCOMPARE(settings.size(), 1);

        // Two mounts: submenus and "Unmount All"; left-click shows the menu.
        const auto b = f.mount(f.makeRepo(QStringLiteral("beta")));
        QVERIFY(b);
        menu = tray.item()->contextMenu();
        QVERIFY(actionWithText(menu, QStringLiteral("alpha"))->menu());
        tray.activate({10, 10});
        menu->hide();
        actionWithText(actionWithText(menu, QStringLiteral("beta"))->menu(), QStringLiteral("Unmount restic Repository"))->trigger();
        QVERIFY(QTest::qWaitFor([&manager] {
            return manager.mounts().size() == 1;
        }));
        QVERIFY(f.mount(f.makeRepo(QStringLiteral("gamma"))));
        menu = tray.item()->contextMenu();
        actionWithText(menu, QStringLiteral("Unmount All"))->trigger();
        QVERIFY(QTest::qWaitFor([&manager] {
            return manager.mounts().empty();
        }));
        QVERIFY(!tray.item()); // last unmount: icon gone
        tray.activate({}); // no item, no mount: nothing happens

        // ShowIcon=false: no icon even while mounted.
        f.raw.showTrayIcon = false;
        manager.applySettings();
        QVERIFY(f.mount(f.makeRepo(QStringLiteral("hidden"))));
        QVERIFY(!tray.item());
    }
};

QTEST_MAIN(TrayTest)
#include "tray_test.moc"
