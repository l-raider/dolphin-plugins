// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "idletracker.h"

#include <QTest>

using namespace resticmount;
using namespace std::chrono_literals;
using Action = IdleTracker::Action;

namespace
{
const QString mp = QStringLiteral("/m/a");

struct FakeClock {
    std::chrono::steady_clock::time_point now{};
};

bool never(const QString &)
{
    return false;
}
bool always(const QString &)
{
    return true;
}
} // namespace

class IdleTrackerTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void warnsThenUnmounts()
    {
        FakeClock clock;
        IdleTracker t([&clock] {
            return clock.now;
        });
        t.setTimeout(30min);
        t.add(mp);
        QCOMPARE(t.remaining(mp), std::optional{std::chrono::seconds{30min}});
        clock.now += 28min;
        QVERIFY(t.check(never, never).empty());
        clock.now += 1min + 30s; // 29:30 idle: within the warning lead
        auto d = t.check(never, never);
        QCOMPARE(d.size(), 1u);
        QCOMPARE(d[0].action, Action::Warn);
        QCOMPARE(d[0].remaining, 30s);
        // Warned only once.
        QVERIFY(t.check(never, never).empty());
        clock.now += 30s;
        d = t.check(never, never);
        QCOMPARE(d.size(), 1u);
        QCOMPARE(d[0].action, Action::Unmount);
        QCOMPARE(t.remaining(mp), std::optional{0s});
    }

    void busyAndPinnedStayActive()
    {
        FakeClock clock;
        IdleTracker t([&clock] {
            return clock.now;
        });
        t.setTimeout(1min);
        t.add(mp);
        clock.now += 5min;
        QVERIFY(t.check(always, never).empty());
        clock.now += 30s;
        QVERIFY(t.check(never, always).empty());
        clock.now += 30s;
        QCOMPARE(t.check(never, never).size(), 1u);
    }

    void keepMountedResets()
    {
        FakeClock clock;
        IdleTracker t([&clock] {
            return clock.now;
        });
        t.setTimeout(2min);
        t.add(mp);
        clock.now += 90s;
        QCOMPARE(t.check(never, never).front().action, Action::Warn);
        t.keepMounted(mp);
        t.keepMounted(QStringLiteral("/unknown"));
        QCOMPARE(t.remaining(mp), std::optional{std::chrono::seconds{2min}});
        clock.now += 90s;
        // Warned again in the new idle period.
        QCOMPARE(t.check(never, never).front().action, Action::Warn);
    }

    void noWarningWhenDisabled()
    {
        FakeClock clock;
        IdleTracker t([&clock] {
            return clock.now;
        });
        t.setTimeout(2min);
        t.setWarnBeforeUnmount(false);
        t.add(mp);
        clock.now += 90s;
        QVERIFY(t.check(never, never).empty());
        clock.now += 30s;
        QCOMPARE(t.check(never, never).front().action, Action::Unmount);
    }

    void disabledAndRemoved()
    {
        FakeClock clock;
        IdleTracker t([&clock] {
            return clock.now;
        });
        t.add(mp);
        clock.now += 1000h;
        QVERIFY(t.check(never, never).empty()); // timeout 0 = never
        QVERIFY(!t.remaining(mp));
        t.setTimeout(1min);
        QVERIFY(!t.remaining(QStringLiteral("/unknown")));
        t.remove(mp);
        clock.now += 1h;
        QVERIFY(t.check(never, never).empty());
    }

    void warnedState()
    {
        FakeClock clock;
        IdleTracker t([&clock] {
            return clock.now;
        });
        t.setTimeout(2min);
        t.add(mp);
        QVERIFY(!t.isWarned(mp));
        clock.now += 70s;
        (void)t.check(never, never);
        QVERIFY(t.isWarned(mp));
        clock.now += 10s;
        (void)t.check(always, never); // in use again
        QVERIFY(!t.isWarned(mp));
        QVERIFY(!t.isWarned(QStringLiteral("/unknown")));
    }

    void nextAction()
    {
        FakeClock clock;
        IdleTracker t([&clock] {
            return clock.now;
        });
        QVERIFY(!t.timeUntilNextAction()); // no timeout
        t.setTimeout(30min);
        QVERIFY(!t.timeUntilNextAction()); // no mounts
        t.add(mp);
        QCOMPARE(t.timeUntilNextAction(), std::optional<std::chrono::milliseconds>{29min}); // the warning
        clock.now += 29min + 53s;
        // A late check warns with 7 s left: the next action is 7 s away, not
        // a whole check interval (the reported bug).
        QCOMPARE(t.check(never, never).front().remaining, 7s);
        QCOMPARE(t.timeUntilNextAction(), std::optional<std::chrono::milliseconds>{7s});
        clock.now += 1h;
        QCOMPARE(t.timeUntilNextAction(), std::optional<std::chrono::milliseconds>{0ms}); // overdue
        t.setWarnBeforeUnmount(false);
        t.keepMounted(mp);
        QCOMPARE(t.timeUntilNextAction(), std::optional<std::chrono::milliseconds>{30min});
        clock.now += 10min;
        t.add(QStringLiteral("/m/b")); // the soonest of several
        QCOMPARE(t.timeUntilNextAction(), std::optional<std::chrono::milliseconds>{20min});
    }

    void defaultClock()
    {
        IdleTracker t;
        t.setTimeout(1min);
        t.add(mp);
        QVERIFY(t.remaining(mp).has_value());
    }
};

QTEST_GUILESS_MAIN(IdleTrackerTest)
#include "idletracker_test.moc"
