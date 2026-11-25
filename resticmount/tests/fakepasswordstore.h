// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "passwordstore.h"

namespace resticmount::test
{

/// A PasswordStore for tests: in memory, availability switchable, counts calls.
class FakePasswordStore final : public PasswordStore
{
public:
    bool available = true;
    int stores = 0;
    int forgets = 0;

    [[nodiscard]] bool isAvailable() override
    {
        return available;
    }
    [[nodiscard]] StoredSecret lookup(const QString &key) override
    {
        return m_memory.lookup(key);
    }
    void store(const QString &key, const StoredSecret &secret) override
    {
        ++stores;
        m_memory.store(key, secret);
    }
    void forgetAll() override
    {
        ++forgets;
        m_memory.forgetAll();
    }

private:
    MemoryPasswordStore m_memory;
};

} // namespace resticmount::test
