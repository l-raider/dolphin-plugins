// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "authflow.h"

#include <utility>

namespace resticmount
{

AuthFlow::AuthFlow(QString key, QString repository, PasswordStore &store)
    : m_key(std::move(key))
    , m_repository(std::move(repository))
    , m_store(store)
{
}

AuthFlow::~AuthFlow()
{
    wipe(m_password);
}

AuthStep AuthFlow::start()
{
    StoredSecret stored = m_store.lookup(m_key);
    switch (stored.kind) {
    case StoredSecret::Kind::NoPassword:
        return attempt(Source::StoredNoPassword, true, {});
    case StoredSecret::Kind::Password: {
        AuthStep step = attempt(Source::StoredPassword, false, stored.password);
        wipe(stored.password);
        return step;
    }
    case StoredSecret::Kind::PasswordRequired:
        return askPassword(AuthStep::DialogReason::None);
    case StoredSecret::Kind::Nothing:
        break;
    }
    return attempt(Source::EmptyProbe, true, {});
}

AuthStep AuthFlow::attemptFinished(AttemptResult result)
{
    if (result == AttemptResult::OtherFailure) {
        return finish(AuthStep{.kind = AuthStep::Kind::Fail, .failure = AuthStep::Failure::Error});
    }
    if (result == AttemptResult::Mounted) {
        if (m_source == Source::EmptyProbe || (m_source == Source::Dialog && m_password.isEmpty())) {
            m_store.store(m_key, StoredSecret{.kind = StoredSecret::Kind::NoPassword, .password = {}, .repository = m_repository});
        } else if (m_source == Source::Dialog && m_remember) {
            m_store.store(m_key, StoredSecret{.kind = StoredSecret::Kind::Password, .password = m_password, .repository = m_repository});
        }
        return finish(AuthStep{.kind = AuthStep::Kind::Done});
    }

    // Wrong password.
    switch (m_source) {
    case Source::StoredNoPassword:
    case Source::EmptyProbe:
        // The repository has a password (now): don't try the empty one again.
        m_store.store(m_key, StoredSecret{.kind = StoredSecret::Kind::PasswordRequired, .password = {}, .repository = m_repository});
        return askPassword(AuthStep::DialogReason::None);
    case Source::StoredPassword:
        return askPassword(AuthStep::DialogReason::StoredRejected);
    case Source::Dialog:
        break;
    }
    if (m_dialogs >= maxPasswordDialogs) {
        return finish(AuthStep{.kind = AuthStep::Kind::Fail, .failure = AuthStep::Failure::WrongPassword});
    }
    return askPassword(AuthStep::DialogReason::WrongPassword);
}

AuthStep AuthFlow::dialogFinished(const std::optional<QString> &password, bool remember)
{
    if (!password) {
        return finish(AuthStep{.kind = AuthStep::Kind::Fail, .failure = AuthStep::Failure::Canceled});
    }
    m_remember = remember && m_store.isAvailable();
    return attempt(Source::Dialog, password->isEmpty(), *password);
}

AuthStep AuthFlow::attempt(Source source, bool noPassword, const QString &password)
{
    m_source = source;
    wipe(m_password);
    m_password = password;
    return AuthStep{.kind = AuthStep::Kind::Attempt, .noPassword = noPassword, .password = password};
}

AuthStep AuthFlow::askPassword(AuthStep::DialogReason reason)
{
    ++m_dialogs;
    return AuthStep{
        .kind = AuthStep::Kind::AskPassword,
        .reason = reason,
        .dialogNumber = m_dialogs,
        .offerRemember = m_store.isAvailable(),
    };
}

AuthStep AuthFlow::finish(AuthStep step)
{
    wipe(m_password);
    return step;
}

} // namespace resticmount
