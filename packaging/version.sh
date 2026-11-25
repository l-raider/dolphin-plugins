#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Prints the version from the top-level CMakeLists.txt's
# "project(dolphin-plugins VERSION x.y.z ...)" line: the one place it is set.
set -euo pipefail
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
version=$(sed -n 's/^project(dolphin-plugins VERSION \([0-9][0-9]*\.[0-9][0-9]*\.[0-9][0-9]*\) .*/\1/p' "$root/CMakeLists.txt")
if [[ -z $version ]]; then
    echo "error: no 'project(dolphin-plugins VERSION x.y.z ...)' line in CMakeLists.txt" >&2
    exit 1
fi
echo "$version"
