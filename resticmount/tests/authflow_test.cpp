// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "authflow.h"
#include "fakepasswordstore.h"

#include <QTest>

using namespace resticmount;
using resticmount::test::FakePasswordStore;
using Kind = AuthStep::Kind;
using Reason = AuthStep::DialogReason;
using SK = StoredSecret::Kind;

namespace
{
const QString key = QStringLiteral("k");
const QString pw = QStringLiteral("secret");
const QString repo = QStringLiteral("/r/repo");
} // namespace

class AuthFlowTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void storedNoPassword()
    {
        FakePasswordStore store;
        store.store(key, {.kind = SK::NoPassword});
        AuthFlow flow(key, repo, store);
        const AuthStep s = flow.start();
        QCOMPARE(s.kind, Kind::Attempt);
        QVERIFY(s.noPassword);
        QCOMPARE(flow.attemptFinished(AttemptResult::Mounted).kind, Kind::Done);
    }

    void storedNoPasswordNowRejected()
    {
        // The repository got a password since: marker replaced, dialog shown.
        FakePasswordStore store;
        store.store(key, {.kind = SK::NoPassword});
        AuthFlow flow(key, repo, store);
        (void)flow.start();
        const AuthStep s = flow.attemptFinished(AttemptResult::WrongPassword);
        QCOMPARE(s.kind, Kind::AskPassword);
        QCOMPARE(s.reason, Reason::None);
        QCOMPARE(store.lookup(key).kind, SK::PasswordRequired);
    }

    void storedPasswordWorks()
    {
        FakePasswordStore store;
        store.store(key, {.kind = SK::Password, .password = pw});
        AuthFlow flow(key, repo, store);
        const AuthStep s = flow.start();
        QCOMPARE(s.kind, Kind::Attempt);
        QVERIFY(!s.noPassword);
        QCOMPARE(s.password, pw);
        const int storesBefore = store.stores;
        QCOMPARE(flow.attemptFinished(AttemptResult::Mounted).kind, Kind::Done);
        QCOMPARE(store.stores, storesBefore);
    }

    void storedPasswordRejectedIsKept()
    {
        FakePasswordStore store;
        store.store(key, {.kind = SK::Password, .password = pw});
        AuthFlow flow(key, repo, store);
        (void)flow.start();
        const AuthStep s = flow.attemptFinished(AttemptResult::WrongPassword);
        QCOMPARE(s.kind, Kind::AskPassword);
        QCOMPARE(s.reason, Reason::StoredRejected);
        QCOMPARE(s.dialogNumber, 1);
        // Not deleted.
        QCOMPARE(store.lookup(key).kind, SK::Password);
        // Ticking Remember with the new one replaces it.
        const AuthStep a = flow.dialogFinished(QStringLiteral("new"), true);
        QCOMPARE(a.password, QStringLiteral("new"));
        QCOMPARE(flow.attemptFinished(AttemptResult::Mounted).kind, Kind::Done);
        QCOMPARE(store.lookup(key).password, QStringLiteral("new"));
    }

    void emptyProbeSucceeds()
    {
        FakePasswordStore store;
        AuthFlow flow(key, repo, store);
        const AuthStep s = flow.start();
        QCOMPARE(s.kind, Kind::Attempt);
        QVERIFY(s.noPassword);
        QCOMPARE(flow.attemptFinished(AttemptResult::Mounted).kind, Kind::Done);
        QCOMPARE(store.lookup(key).kind, SK::NoPassword);
        QCOMPARE(store.lookup(key).repository, repo);
    }

    void emptyProbeOnlyOnce()
    {
        FakePasswordStore store;
        {
            AuthFlow flow(key, repo, store);
            (void)flow.start();
            const AuthStep s = flow.attemptFinished(AttemptResult::WrongPassword);
            QCOMPARE(s.kind, Kind::AskPassword);
            QVERIFY(s.offerRemember);
            QCOMPARE(store.lookup(key).kind, SK::PasswordRequired);
            // Not remembered this time.
            (void)flow.dialogFinished(pw, false);
            QCOMPARE(flow.attemptFinished(AttemptResult::Mounted).kind, Kind::Done);
            QCOMPARE(store.lookup(key).kind, SK::PasswordRequired);
        }
        // Next mount: straight to the dialog, no empty probe.
        AuthFlow again(key, repo, store);
        const AuthStep s = again.start();
        QCOMPARE(s.kind, Kind::AskPassword);
        QCOMPARE(s.reason, Reason::None);
        QCOMPARE(s.dialogNumber, 1);
    }

    void threeWrongDialogs()
    {
        FakePasswordStore store;
        store.store(key, {.kind = SK::PasswordRequired});
        AuthFlow flow(key, repo, store);
        AuthStep s = flow.start();
        for (int i = 1; i <= maxPasswordDialogs; ++i) {
            QCOMPARE(s.kind, Kind::AskPassword);
            QCOMPARE(s.dialogNumber, i);
            QCOMPARE(s.reason, i == 1 ? Reason::None : Reason::WrongPassword);
            QCOMPARE(flow.dialogFinished(QStringLiteral("wrong"), true).kind, Kind::Attempt);
            s = flow.attemptFinished(AttemptResult::WrongPassword);
        }
        QCOMPARE(s.kind, Kind::Fail);
        QCOMPARE(s.failure, AuthStep::Failure::WrongPassword);
        QCOMPARE(store.lookup(key).kind, SK::PasswordRequired);
    }

    void cancel()
    {
        FakePasswordStore store;
        store.store(key, {.kind = SK::PasswordRequired});
        AuthFlow flow(key, repo, store);
        (void)flow.start();
        const AuthStep s = flow.dialogFinished(std::nullopt, false);
        QCOMPARE(s.kind, Kind::Fail);
        QCOMPARE(s.failure, AuthStep::Failure::Canceled);
    }

    void otherFailure()
    {
        FakePasswordStore store;
        AuthFlow flow(key, repo, store);
        (void)flow.start();
        const AuthStep s = flow.attemptFinished(AttemptResult::OtherFailure);
        QCOMPARE(s.kind, Kind::Fail);
        QCOMPARE(s.failure, AuthStep::Failure::Error);
    }

    void emptyPasswordTypedMeansNoPassword()
    {
        FakePasswordStore store;
        store.store(key, {.kind = SK::PasswordRequired});
        AuthFlow flow(key, repo, store);
        (void)flow.start();
        const AuthStep s = flow.dialogFinished(QString(), true);
        QCOMPARE(s.kind, Kind::Attempt);
        QVERIFY(s.noPassword);
        QCOMPARE(flow.attemptFinished(AttemptResult::Mounted).kind, Kind::Done);
        QCOMPARE(store.lookup(key).kind, SK::NoPassword);
    }

    void rememberIgnoredWithoutStore()
    {
        FakePasswordStore primary;
        FallbackPasswordStore store(primary);
        primary.available = false;
        AuthFlow flow(key, repo, store);
        (void)flow.start();
        const AuthStep s = flow.attemptFinished(AttemptResult::WrongPassword);
        QVERIFY(!s.offerRemember);
        (void)flow.dialogFinished(pw, true);
        QCOMPARE(flow.attemptFinished(AttemptResult::Mounted).kind, Kind::Done);
        // Marker kept in memory, password not stored anywhere.
        QCOMPARE(store.lookup(key).kind, SK::PasswordRequired);
        QCOMPARE(primary.stores, 0);
    }
};

QTEST_GUILESS_MAIN(AuthFlowTest)
#include "authflow_test.moc"
