// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#include "repocheck.h"

#include "unixfd.h"

#include <QFile>

#include <array>
#include <cerrno>
#include <dirent.h>
#include <string_view>
#include <sys/stat.h>

namespace resticmount
{
namespace
{
constexpr off_t configMinSize = 33;
constexpr off_t configMaxSize = 4096;
constexpr std::size_t keyNameLength = 64;

enum class Stat {
    Ok,
    Missing,
    Denied,
};

/// EACCES or EPERM.
[[nodiscard]] bool isDenied(int err) noexcept
{
    return err == EACCES || err == EPERM;
}

/// stat(), following symlinks.
[[nodiscard]] Stat statPath(const QByteArray &path, struct stat &st) noexcept
{
    if (::stat(path.constData(), &st) == 0) {
        return Stat::Ok;
    }
    return isDenied(errno) ? Stat::Denied : Stat::Missing;
}

[[nodiscard]] constexpr bool isKeyName(std::string_view name) noexcept
{
    if (name.size() != keyNameLength) {
        return false;
    }
    for (const char c : name) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
            return false;
        }
    }
    return true;
}

static_assert(isKeyName("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"));
static_assert(!isKeyName("0123456789ABCDEF0123456789abcdef0123456789abcdef0123456789abcdef"));
static_assert(!isKeyName("abc"));

/// Ok: a key file exists; Missing: listable but none (or not a directory);
/// Denied: EACCES/EPERM listing it, or stat'ing a key-named entry when no
/// key was found (`keys/` readable but not searchable).
[[nodiscard]] Stat hasKeyFile(const QByteArray &keys)
{
    const DirHandle dir{::opendir(keys.constData())};
    if (!dir) {
        return isDenied(errno) ? Stat::Denied : Stat::Missing;
    }
    bool denied = false;
    while (true) {
        errno = 0;
        const dirent *entry = ::readdir(dir.get());
        if (entry == nullptr) {
            denied = denied || isDenied(errno);
            break;
        }
        const std::string_view name{static_cast<const char *>(entry->d_name)};
        if (!isKeyName(name)) {
            continue;
        }
        struct stat st{};
        const QByteArray path = keys + '/' + QByteArray(name.data(), static_cast<qsizetype>(name.size()));
        if (::stat(path.constData(), &st) == 0) {
            if (S_ISREG(st.st_mode)) {
                return Stat::Ok;
            }
        } else if (isDenied(errno)) {
            denied = true;
        }
    }
    return denied ? Stat::Denied : Stat::Missing;
}
} // namespace

RepoCheck isResticRepo(const QString &dir)
{
    const QByteArray base = QFile::encodeName(dir);
    struct stat st{};

    switch (statPath(base + "/config", st)) {
    case Stat::Denied:
        return RepoCheck::NotSearchable;
    case Stat::Missing:
        return RepoCheck::NotRepo;
    case Stat::Ok:
        break;
    }
    if (!S_ISREG(st.st_mode) || st.st_size < configMinSize || st.st_size > configMaxSize) {
        return RepoCheck::NotRepo;
    }

    // From here on `config` looks real, so EACCES means "repo not readable".
    bool denied = false;
    constexpr std::array subdirs{"/snapshots", "/data"};
    for (const char *subdir : subdirs) {
        switch (statPath(base + subdir, st)) {
        case Stat::Denied:
            denied = true;
            break;
        case Stat::Missing:
            return RepoCheck::NotRepo;
        case Stat::Ok:
            if (!S_ISDIR(st.st_mode)) {
                return RepoCheck::NotRepo;
            }
            break;
        }
    }
    switch (hasKeyFile(base + "/keys")) {
    case Stat::Denied:
        denied = true;
        break;
    case Stat::Missing:
        return RepoCheck::NotRepo;
    case Stat::Ok:
        break;
    }
    return denied ? RepoCheck::RepoNotReadable : RepoCheck::Repo;
}

} // namespace resticmount
