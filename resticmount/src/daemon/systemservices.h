// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "services.h"

namespace resticmount
{

/// Unmounts with fusermount3 (the program is configurable for tests).
class FuseUnmounter final : public Unmounter
{
public:
    explicit FuseUnmounter(QString program = QStringLiteral("fusermount3"), std::chrono::milliseconds timeout = std::chrono::seconds{10});
    bool unmount(const QString &mountPoint, bool lazy) override;

private:
    QString m_program;
    std::chrono::milliseconds m_timeout;
};

/// Opens folders with KIO::OpenUrlJob (a new Dolphin window or tab, §3).
class KioUrlOpener final : public UrlOpener
{
public:
    void openFolder(const QString &path, const QString &activationToken) override;
};

} // namespace resticmount
