// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QHash>
#include <QString>

namespace resticmount
{

/// What is remembered for a repository (keyed by walletKey()).
struct StoredSecret {
    enum class Kind {
        /// Nothing known yet.
        Nothing,
        /// The repository has no password (--insecure-no-password works).
        NoPassword,
        /// The empty password was tried and rejected: always ask.
        PasswordRequired,
        /// A remembered password.
        Password,
    };
    Kind kind = Kind::Nothing;
    QString password;
    /// The repository path, for display only (e.g. in KWallet Manager).
    QString repository;

    friend bool operator==(const StoredSecret &, const StoredSecret &) = default;
};

/// Where passwords and markers are remembered (KWallet in the daemon).
class PasswordStore
{
public:
    PasswordStore() = default;
    virtual ~PasswordStore() = default;
    PasswordStore(const PasswordStore &) = delete;
    PasswordStore &operator=(const PasswordStore &) = delete;
    PasswordStore(PasswordStore &&) = delete;
    PasswordStore &operator=(PasswordStore &&) = delete;

    /// Whether the store can be used now (wallet enabled and open).
    [[nodiscard]] virtual bool isAvailable() = 0;
    [[nodiscard]] virtual StoredSecret lookup(const QString &key) = 0;
    virtual void store(const QString &key, const StoredSecret &secret) = 0;
    /// Forgets every entry (settings dialog "Forget all remembered passwords").
    virtual void forgetAll() = 0;
};

/// A PasswordStore kept in memory, for the daemon's lifetime.
class MemoryPasswordStore final : public PasswordStore
{
public:
    [[nodiscard]] bool isAvailable() override;
    [[nodiscard]] StoredSecret lookup(const QString &key) override;
    void store(const QString &key, const StoredSecret &secret) override;
    void forgetAll() override;

private:
    QHash<QString, StoredSecret> m_entries;
};

/**
 * The store the password flow uses: the primary store (the wallet) when it is
 * available, otherwise markers (NoPassword, PasswordRequired) are kept in
 * memory. Passwords are never kept in memory: without a wallet there is no
 * "Remember password" checkbox.
 */
class FallbackPasswordStore final : public PasswordStore
{
public:
    explicit FallbackPasswordStore(PasswordStore &primary);

    /// Whether the primary store is available ("Remember password" possible).
    [[nodiscard]] bool isAvailable() override;
    [[nodiscard]] StoredSecret lookup(const QString &key) override;
    void store(const QString &key, const StoredSecret &secret) override;
    void forgetAll() override;

private:
    PasswordStore &m_primary;
    MemoryPasswordStore m_memory;
};

/// Overwrites the characters of @p secret before clearing it. Best effort:
/// Qt may hold other copies we can't reach.
void wipe(QString &secret);

} // namespace resticmount
