// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "passwordstore.h"

#include <QString>

#include <optional>

namespace resticmount
{

/// Number of password dialogs before giving up.
inline constexpr int maxPasswordDialogs = 3;

/// What the caller must do next.
struct AuthStep {
    enum class Kind {
        /// Start restic with `password` (or --insecure-no-password when
        /// `noPassword`), then call AuthFlow::attemptFinished().
        Attempt,
        /// Show the password dialog, then call AuthFlow::dialogFinished().
        AskPassword,
        /// Mounted; nothing more to do.
        Done,
        /// Give up; see `failure`.
        Fail,
    };
    /// Why the dialog is shown (selects its message).
    enum class DialogReason {
        /// First dialog: no message.
        None,
        /// The remembered password was rejected.
        StoredRejected,
        /// The password typed in the previous dialog was wrong.
        WrongPassword,
    };
    enum class Failure {
        /// The user cancelled the dialog.
        Canceled,
        /// maxPasswordDialogs wrong passwords.
        WrongPassword,
        /// restic failed for another reason (details are with the caller).
        Error,
    };

    Kind kind = Kind::Fail;
    bool noPassword = false;
    QString password;
    DialogReason reason = DialogReason::None;
    /// 1-based number of this dialog.
    int dialogNumber = 0;
    /// Whether to offer "Remember password" (the store is available).
    bool offerRemember = false;
    Failure failure = Failure::Error;
};

/// Result of one restic start, reported to AuthFlow::attemptFinished().
enum class AttemptResult {
    Mounted,
    WrongPassword,
    /// Any other failure: the flow ends with Failure::Error.
    OtherFailure,
};

/**
 * The password flow for mounting one repository (§2), as a state machine
 * with no UI or process code, so it can be tested completely:
 * 1. a "no password" marker → mount with --insecure-no-password;
 * 2. a remembered password → try it;
 * 3. nothing known → try the empty password once; remember the outcome
 *    (NoPassword or PasswordRequired marker);
 * 4. at most maxPasswordDialogs dialogs;
 * 5. store a typed password only if "Remember" was ticked;
 * 6. a rejected remembered password is not deleted; the dialog says so.
 */
class AuthFlow
{
public:
    /// @p key: walletKey() of the repository; @p repository: its path,
    /// stored next to remembered entries for display.
    AuthFlow(QString key, QString repository, PasswordStore &store);
    ~AuthFlow();
    AuthFlow(const AuthFlow &) = delete;
    AuthFlow &operator=(const AuthFlow &) = delete;
    AuthFlow(AuthFlow &&) = delete;
    AuthFlow &operator=(AuthFlow &&) = delete;

    /// The first step.
    [[nodiscard]] AuthStep start();
    /// Reports the outcome of the last Attempt step.
    [[nodiscard]] AuthStep attemptFinished(AttemptResult result);
    /// Reports the dialog outcome: nullopt when cancelled. An empty password
    /// means "no password" (--insecure-no-password).
    [[nodiscard]] AuthStep dialogFinished(const std::optional<QString> &password, bool remember);

private:
    enum class Source {
        StoredNoPassword,
        StoredPassword,
        EmptyProbe,
        Dialog,
    };

    [[nodiscard]] AuthStep attempt(Source source, bool noPassword, const QString &password);
    [[nodiscard]] AuthStep askPassword(AuthStep::DialogReason reason);
    [[nodiscard]] AuthStep finish(AuthStep step);

    QString m_key;
    QString m_repository;
    PasswordStore &m_store;
    Source m_source = Source::EmptyProbe;
    QString m_password;
    bool m_remember = false;
    int m_dialogs = 0;
};

} // namespace resticmount
