#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Removes everything the builds generate, like `cargo clean`: build/ (every
# preset's build tree, the restic test fixtures, build/packages/) and the
# ./result link from nix-build. Sources are never touched.
#
# FUSE mounts below build/ (a test or daemon that didn't finish) are unmounted
# first; if one can't be, nothing is removed. rm never crosses into another
# file system.
#
# Usage: ./cleanup-build.sh [--keep-fixtures] [--keep-packages] [-n|--dry-run]
#   --keep-fixtures  keep build/restic-fixtures (slow to recreate)
#   --keep-packages  keep build/packages (built rpm/deb files)
#   --dry-run        only print what would be removed

set -euo pipefail

root=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
build="$root/build"
keep=()
dry=0

for arg in "$@"; do
    case $arg in
    --keep-fixtures) keep+=(restic-fixtures) ;;
    --keep-packages) keep+=(packages) ;;
    -n | --dry-run) dry=1 ;;
    -h | --help)
        sed -n '3,16s/^# \{0,1\}//p' "${BASH_SOURCE[0]}"
        exit 0
        ;;
    *)
        echo "unknown option: $arg (see --help)" >&2
        exit 2
        ;;
    esac
done

run() {
    if ((dry)); then
        echo "would run: $*"
    else
        "$@"
    fi
}

# Mount points below build/, deepest first (field 5 of mountinfo; octal
# escapes such as \040 for spaces decoded).
mounts=()
if [[ -d $build ]]; then
    while IFS= read -r m; do
        mounts+=("$m")
    done < <(awk -v b="$build/" 'index($5, b) == 1 { print $5 }' /proc/self/mountinfo |
        while IFS= read -r m; do printf '%b\n' "$m"; done | sort -r)
fi
for m in "${mounts[@]}"; do
    if ! run fusermount3 -u "$m" 2>/dev/null && ! run fusermount3 -uz "$m"; then
        echo "can't unmount $m; nothing removed" >&2
        exit 1
    fi
done

targets=()
if [[ -d $build ]]; then
    for entry in "$build"/* "$build"/.[!.]*; do
        [[ -e $entry || -L $entry ]] || continue
        name=$(basename "$entry")
        for k in "${keep[@]}"; do
            [[ $name == "$k" ]] && continue 2
        done
        targets+=("$entry")
    done
fi
[[ -L $root/result ]] && targets+=("$root/result")

if ((${#targets[@]} == 0)); then
    echo "nothing to clean"
    exit 0
fi
# restic makes its repository files read-only; rm -rf removes them anyway as
# long as their folders are writable, so make sure they are.
for t in "${targets[@]}"; do
    [[ -d $t && ! -L $t ]] && run chmod -R u+w "$t"
done
run rm -rf --one-file-system -- "${targets[@]}"
if ((${#keep[@]} == 0)) && ((!dry)) && [[ -d $build ]]; then
    rmdir "$build" 2>/dev/null || true
fi
((dry)) || printf 'removed %s\n' "${targets[@]#"$root/"}"
