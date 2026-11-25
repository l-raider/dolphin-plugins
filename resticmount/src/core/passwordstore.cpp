// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "passwordstore.h"

namespace resticmount
{

bool MemoryPasswordStore::isAvailable()
{
    return true;
}

StoredSecret MemoryPasswordStore::lookup(const QString &key)
{
    return m_entries.value(key);
}

void MemoryPasswordStore::store(const QString &key, const StoredSecret &secret)
{
    m_entries.insert(key, secret);
}

void MemoryPasswordStore::forgetAll()
{
    for (StoredSecret &secret : m_entries) {
        wipe(secret.password);
    }
    m_entries.clear();
}

FallbackPasswordStore::FallbackPasswordStore(PasswordStore &primary)
    : m_primary(primary)
{
}

bool FallbackPasswordStore::isAvailable()
{
    return m_primary.isAvailable();
}

StoredSecret FallbackPasswordStore::lookup(const QString &key)
{
    if (m_primary.isAvailable()) {
        return m_primary.lookup(key);
    }
    return m_memory.lookup(key);
}

void FallbackPasswordStore::store(const QString &key, const StoredSecret &secret)
{
    if (m_primary.isAvailable()) {
        m_primary.store(key, secret);
    } else if (secret.kind != StoredSecret::Kind::Password) {
        m_memory.store(key, secret);
    }
}

void FallbackPasswordStore::forgetAll()
{
    m_memory.forgetAll();
    if (m_primary.isAvailable()) {
        m_primary.forgetAll();
    }
}

void wipe(QString &secret)
{
    secret.fill(QChar(0));
    secret.clear();
}

} // namespace resticmount
