// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "passwordstore.h"

#include <memory>

namespace KWallet
{
class Wallet;
}

namespace resticmount
{

/// The KWallet folder for our entries.
inline constexpr auto walletFolder = "dolphin-restic-mount";

/**
 * The remembered passwords in KWallet, folder dolphin-restic-mount. One map
 * entry per repository, keyed by walletKey(): {kind, password, repository}.
 *
 * Deliberately thin: all decisions are in AuthFlow / FallbackPasswordStore.
 * Excluded from automated tests and coverage (an unattended wallet can't be
 * created in an isolated test session, verified 2026-11-25); covered by the
 * manual checklist.
 */
class KWalletPasswordStore final : public PasswordStore
{
public:
    KWalletPasswordStore();
    ~KWalletPasswordStore() override;
    KWalletPasswordStore(const KWalletPasswordStore &) = delete;
    KWalletPasswordStore &operator=(const KWalletPasswordStore &) = delete;
    KWalletPasswordStore(KWalletPasswordStore &&) = delete;
    KWalletPasswordStore &operator=(KWalletPasswordStore &&) = delete;

    [[nodiscard]] bool isAvailable() override;
    [[nodiscard]] StoredSecret lookup(const QString &key) override;
    void store(const QString &key, const StoredSecret &secret) override;
    void forgetAll() override;

private:
    /// Opens the wallet and selects our folder; false if that fails.
    bool open();

    std::unique_ptr<KWallet::Wallet> m_wallet;
    bool m_failed = false;
};

} // namespace resticmount
