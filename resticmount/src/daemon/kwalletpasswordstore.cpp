// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "kwalletpasswordstore.h"

#include <KWallet>

#include <QMap>

namespace resticmount
{
namespace
{
const auto fieldKind = QStringLiteral("kind");
const auto fieldPassword = QStringLiteral("password");
const auto fieldRepository = QStringLiteral("repository");

QString kindName(StoredSecret::Kind kind)
{
    switch (kind) {
    case StoredSecret::Kind::NoPassword:
        return QStringLiteral("no-password");
    case StoredSecret::Kind::PasswordRequired:
        return QStringLiteral("password-required");
    case StoredSecret::Kind::Password:
        return QStringLiteral("password");
    case StoredSecret::Kind::Nothing:
        break;
    }
    return {};
}

StoredSecret::Kind kindFromName(const QString &name)
{
    if (name == QLatin1String("no-password")) {
        return StoredSecret::Kind::NoPassword;
    }
    if (name == QLatin1String("password-required")) {
        return StoredSecret::Kind::PasswordRequired;
    }
    if (name == QLatin1String("password")) {
        return StoredSecret::Kind::Password;
    }
    return StoredSecret::Kind::Nothing;
}
} // namespace

KWalletPasswordStore::KWalletPasswordStore() = default;
KWalletPasswordStore::~KWalletPasswordStore() = default;

bool KWalletPasswordStore::open()
{
    if (m_wallet && m_wallet->isOpen()) {
        return true;
    }
    if (m_failed || !KWallet::Wallet::isEnabled()) {
        return false;
    }
    m_wallet.reset(KWallet::Wallet::openWallet(KWallet::Wallet::LocalWallet(), 0, KWallet::Wallet::Synchronous));
    const QString folder = QString::fromLatin1(walletFolder);
    if (!m_wallet || (!m_wallet->hasFolder(folder) && !m_wallet->createFolder(folder)) || !m_wallet->setFolder(folder)) {
        // Don't ask again for every request (the user may have declined).
        m_wallet.reset();
        m_failed = true;
        return false;
    }
    return true;
}

bool KWalletPasswordStore::isAvailable()
{
    return open();
}

StoredSecret KWalletPasswordStore::lookup(const QString &key)
{
    QMap<QString, QString> map;
    if (!open() || m_wallet->readMap(key, map) != 0) {
        return {};
    }
    return StoredSecret{
        .kind = kindFromName(map.value(fieldKind)),
        .password = map.value(fieldPassword),
        .repository = map.value(fieldRepository),
    };
}

void KWalletPasswordStore::store(const QString &key, const StoredSecret &secret)
{
    if (!open()) {
        return;
    }
    QMap<QString, QString> map{{fieldKind, kindName(secret.kind)}, {fieldRepository, secret.repository}};
    if (secret.kind == StoredSecret::Kind::Password) {
        map.insert(fieldPassword, secret.password);
    }
    m_wallet->writeMap(key, map);
}

void KWalletPasswordStore::forgetAll()
{
    if (!open()) {
        return;
    }
    const QString folder = QString::fromLatin1(walletFolder);
    m_wallet->removeFolder(folder);
    m_wallet->createFolder(folder);
    m_wallet->setFolder(folder);
}

} // namespace resticmount
