// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fakepasswordstore.h"
#include "passwordstore.h"

#include <QTest>

using namespace resticmount;
using resticmount::test::FakePasswordStore;
using SK = StoredSecret::Kind;

class PasswordStoreTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void memory()
    {
        MemoryPasswordStore store;
        QVERIFY(store.isAvailable());
        QCOMPARE(store.lookup(QStringLiteral("a")).kind, SK::Nothing);
        store.store(QStringLiteral("a"), {.kind = SK::Password, .password = QStringLiteral("p")});
        QCOMPARE(store.lookup(QStringLiteral("a")).password, QStringLiteral("p"));
        store.forgetAll();
        QCOMPARE(store.lookup(QStringLiteral("a")).kind, SK::Nothing);
    }

    void fallbackUsesPrimaryWhenAvailable()
    {
        FakePasswordStore primary;
        FallbackPasswordStore store(primary);
        QVERIFY(store.isAvailable());
        store.store(QStringLiteral("a"), {.kind = SK::Password, .password = QStringLiteral("p")});
        QCOMPARE(primary.lookup(QStringLiteral("a")).kind, SK::Password);
        QCOMPARE(store.lookup(QStringLiteral("a")).kind, SK::Password);
        store.forgetAll();
        QCOMPARE(primary.forgets, 1);
    }

    void fallbackKeepsOnlyMarkersInMemory()
    {
        FakePasswordStore primary;
        primary.available = false;
        FallbackPasswordStore store(primary);
        QVERIFY(!store.isAvailable());
        store.store(QStringLiteral("a"), {.kind = SK::NoPassword});
        store.store(QStringLiteral("b"), {.kind = SK::Password, .password = QStringLiteral("p")});
        QCOMPARE(store.lookup(QStringLiteral("a")).kind, SK::NoPassword);
        QCOMPARE(store.lookup(QStringLiteral("b")).kind, SK::Nothing);
        QCOMPARE(primary.stores, 0);
        store.forgetAll();
        QCOMPARE(store.lookup(QStringLiteral("a")).kind, SK::Nothing);
        QCOMPARE(primary.forgets, 0);
    }

    void wipeClears()
    {
        QString s = QStringLiteral("secret");
        wipe(s);
        QVERIFY(s.isEmpty());
    }
};

QTEST_GUILESS_MAIN(PasswordStoreTest)
#include "passwordstore_test.moc"
