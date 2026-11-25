// SPDX-FileCopyrightText: 2026 lraider
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <dirent.h>
#include <memory>
#include <unistd.h>
#include <utility>

namespace resticmount
{

/// RAII owner of a POSIX file descriptor (R.1).
class UniqueFd
{
public:
    UniqueFd() noexcept = default;
    explicit UniqueFd(int fd) noexcept
        : m_fd(fd)
    {
    }
    ~UniqueFd()
    {
        reset();
    }
    UniqueFd(const UniqueFd &) = delete;
    UniqueFd &operator=(const UniqueFd &) = delete;
    UniqueFd(UniqueFd &&other) noexcept
        : m_fd(std::exchange(other.m_fd, -1))
    {
    }
    UniqueFd &operator=(UniqueFd &&other) noexcept
    {
        if (this != &other) {
            reset(std::exchange(other.m_fd, -1));
        }
        return *this;
    }

    [[nodiscard]] int get() const noexcept
    {
        return m_fd;
    }
    [[nodiscard]] bool isValid() const noexcept
    {
        return m_fd >= 0;
    }
    /// Gives up ownership without closing.
    [[nodiscard]] int release() noexcept
    {
        return std::exchange(m_fd, -1);
    }
    void reset(int fd = -1) noexcept
    {
        if (m_fd >= 0) {
            ::close(m_fd);
        }
        m_fd = fd;
    }

private:
    int m_fd = -1;
};

struct DirCloser {
    void operator()(DIR *dir) const noexcept
    {
        ::closedir(dir);
    }
};

/// RAII owner of an opendir() handle.
using DirHandle = std::unique_ptr<DIR, DirCloser>;

} // namespace resticmount
