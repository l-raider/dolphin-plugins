#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Vendored from kio-restic (tools/restic-test-setup.sh, same author, same
# license) for the resticmount integration tests. Changes: the test directory
# variable (RESTICMOUNT_TEST_DIR), its default, and the marker file name.
# "spec §..." references are to kio-restic's specification.
#
# Builds the restic test environment from scratch with the restic CLI
# (never rustic).
#
# Everything is written below $RESTICMOUNT_TEST_DIR (default:
# build/restic-fixtures in the checkout). See --help.
#
# Scenarios: see --list. Content scenarios live in the source trees (small,
# tiny, main); manifests and restic oracles are written next to them.

set -euo pipefail

export TZ=UTC LC_ALL=C
umask 022

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
readonly ROOT
readonly SCRIPT_PATH="$ROOT/tools/restic-test-setup.sh"
readonly RESTIC_MIN_VERSION=0.17.0
# Fixed key for seeded, deterministic content (not a secret).
readonly CONTENT_KEY=000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f

# Scenarios, built in two phases. Each has a build_<name> function, with '-'
# replaced by '_'. Scenarios within a phase are independent and build in
# parallel; phase 2 scenarios copy or embed phase 1 repos.
readonly PHASE1=(nopw empty pw-v1 pw-v2-nocompress pw-v2-maxcompress pack-min multikey
    pw-v2-default history tz-offset many-snapshots corrupt-data corrupt-tree missing-pack)
readonly PHASE2=(nested noaccess noaccess-root readonly live-nopw live-history stale-lock decoys)
readonly SCENARIOS=("${PHASE1[@]}" "${PHASE2[@]}")

usage() {
    cat <<EOF
Usage: tools/restic-test-setup.sh [options]
       tools/restic-test-setup.sh mutate live-<repo> add-snapshot|forget-prune|add-key

mutate changes a repos/live-* copy (made from nopw and history) for refresh
tests: add a snapshot of the tiny tree, forget the oldest snapshot and prune,
or add a key (password in passwords/live-<repo>-extra.txt).

Builds the restic test environment under \$RESTICMOUNT_TEST_DIR
(default: build/restic-fixtures in the checkout).

A full build first deletes everything in the test directory except cache/
and manual/ (a place for hand-made test repos), and --clean deletes the
whole directory. So the script refuses a directory it didn't make: one that
is not empty and has no .resticmount-fixtures marker (or stamp/env.sh from an
older build), and always refuses /, \$HOME, their parents and the
repository checkout.

Options:
  --force        rebuild even if the stamp says everything is up to date
  --clean        remove the test environment and exit
  --print-test-dir  print the test directory, check it as above, and exit
  --quick        small trees only (budget: <= 30 s, <= 200 MiB)
  --only <name>  build only this scenario (see --list)
  --list         list scenarios and exit
  -h, --help     show this help
EOF
}

log() { printf '%s\n' "$*" >&2; }
die() {
    log "error: $*"
    exit 1
}

# ---- options ----

force=0 clean=0 quick=0 only="" list=0 mutate=0 print_dir=0
mutate_args=()
while (($#)); do
    case $1 in
    --force) force=1 ;;
    --clean) clean=1 ;;
    --quick) quick=1 ;;
    --only)
        (($# >= 2)) || die "--only needs a scenario name"
        only=$2
        shift
        ;;
    --list) list=1 ;;
    --print-test-dir) print_dir=1 ;;
    -h | --help)
        usage
        exit 0
        ;;
    mutate)
        mutate=1
        shift
        mutate_args=("$@")
        break
        ;;
    *) die "unknown option: $1 (see --help)" ;;
    esac
    shift
done

if ((list)); then
    printf '%s\n' "${SCENARIOS[@]}"
    exit 0
fi
if [[ -n $only ]] && ! printf '%s\n' "${SCENARIOS[@]}" | grep -qxF -- "$only"; then
    die "unknown scenario: $only (see --list)"
fi

# ---- test directory ----

# Fixed default; the resticmount CMake build passes RESTICMOUNT_TEST_DIR.
TEST_DIR=${RESTICMOUNT_TEST_DIR:-$ROOT/../build/restic-fixtures}
readonly TEST_DIR
export RESTIC_CACHE_DIR="$TEST_DIR/cache"

# Removes $1 even if it contains read-only files or mode-000 dirs.
force_remove() {
    [[ -e $1 || -L $1 ]] || return 0
    chmod -R u+rwX "$1" 2>/dev/null || true
    rm -rf "$1"
}

# The marker a build leaves in the test directory, so the destructive paths
# (full rebuild, --clean) never act on a directory the script didn't make.
readonly MARKER=.resticmount-fixtures

# Refuses a test directory that the script must never wipe.
check_test_dir() {
    local dir home root_dir
    dir=$(realpath -m -- "$TEST_DIR")
    home=$(realpath -m -- "${HOME:-/}")
    root_dir=$(realpath -m -- "$ROOT")
    [[ $dir != / ]] || die "refusing to use / as the test directory"
    if [[ $home == "$dir" || $home == "$dir"/* ]]; then
        die "refusing to use $TEST_DIR as the test directory: it is \$HOME or contains it"
    fi
    if [[ $root_dir == "$dir" || $root_dir == "$dir"/* ]]; then
        die "refusing to use $TEST_DIR as the test directory: it is the checkout or contains it"
    fi
    [[ -e $dir ]] || return 0
    [[ -d $dir ]] || die "$TEST_DIR is not a directory"
    if [[ -n $(find "$dir" -mindepth 1 -maxdepth 1 -print -quit) && ! -e $dir/$MARKER && ! -e $dir/stamp && ! -e $dir/env.sh ]]; then
        die "refusing to use $TEST_DIR as the test directory: it is not empty and was not made by this script (no $MARKER)"
    fi
}
check_test_dir

if ((print_dir)); then
    printf '%s\n' "$TEST_DIR"
    exit 0
fi

if ((clean)); then
    force_remove "$TEST_DIR"
    log "removed $TEST_DIR"
    exit 0
fi

# ---- preflight ----

version_ge() { [[ $(printf '%s\n%s\n' "$2" "$1" | sort -V | head -n1) == "$2" ]]; }

command -v restic >/dev/null || die "restic not found (need >= $RESTIC_MIN_VERSION)"
for tool in jq openssl; do
    command -v "$tool" >/dev/null || die "$tool not found"
done
RESTIC_VERSION=$(restic version | awk '{print $2}')
readonly RESTIC_VERSION
version_ge "$RESTIC_VERSION" "$RESTIC_MIN_VERSION" ||
    die "restic $RESTIC_VERSION is too old (need >= $RESTIC_MIN_VERSION for --insecure-no-password)"



# ---- capability probes: try things instead of checking `id -u` ----

declare -A CAN=()
probe_capabilities() {
    local probe="$TEST_DIR/.probe"
    force_remove "$probe"
    mkdir -p "$probe"

    CAN[mknod]=0
    if mknod "$probe/dev" c 1 3 2>/dev/null; then CAN[mknod]=1; fi

    CAN[mode000]=0
    mkdir "$probe/locked"
    chmod 000 "$probe/locked"
    if ! ls "$probe/locked" >/dev/null 2>&1; then CAN[mode000]=1; fi
    chmod 755 "$probe/locked"

    CAN[xattr]=0
    touch "$probe/x"
    if command -v setfattr >/dev/null && setfattr -n user.probe -v 1 "$probe/x" 2>/dev/null; then CAN[xattr]=1; fi

    CAN[fuse]=0
    if command -v fusermount3 >/dev/null && [[ -r /dev/fuse && -w /dev/fuse ]]; then CAN[fuse]=1; fi

    CAN[python3]=0
    if command -v python3 >/dev/null; then CAN[python3]=1; fi

    force_remove "$probe"
}

# ---- skips ----

SKIPS_FILE="$TEST_DIR/expected/skips.txt"
# skip <scenario> <reason>: records a skipped scenario (machine-readable).
skip() {
    grep -q "^$1	" "$SKIPS_FILE" 2>/dev/null && return 0
    log "SKIP $1: $2"
    printf '%s\t%s\n' "$1" "$2" >>"$SKIPS_FILE"
}

# ---- helpers ----

# content <iv-number> <size>: deterministic pseudo-random bytes on stdout.
content() {
    # CTR output is as long as its input, so no `head` on the output (which
    # would kill openssl with SIGPIPE under pipefail).
    head -c "$2" /dev/zero | openssl enc -aes-256-ctr -K "$CONTENT_KEY" -iv "$(printf '%032x' "$1")" -nosalt
}

password_file() { printf '%s/passwords/%s.txt\n' "$TEST_DIR" "$1"; }

# Writes a throwaway password for repo $1.
make_password() {
    local file
    file=$(password_file "$1")
    mkdir -p "$TEST_DIR/passwords"
    printf 'throwaway-%s-password\n' "$1" >"$file"
    chmod 600 "$file"
}

# restic_for <repo> <args...>: runs restic with the repo's credentials.
restic_for() {
    local repo=$1
    shift
    local auth=(--insecure-no-password)
    [[ -f $(password_file "$repo") ]] && auth=(--password-file "$(password_file "$repo")")
    restic --repo "$TEST_DIR/repos/$repo" "${auth[@]}" --quiet "$@"
}

# note_repo <repo> <password\tformat\tcompression\tpack size>: records a
# repo's settings, snapshot count and size for the summary table. Call it
# before making the repo unreadable. Stored in a file, since scenarios build
# in parallel subshells.
note_repo() {
    local dir="$TEST_DIR/repos/$1" snaps size
    snaps=$(find "$dir/snapshots" -type f | wc -l)
    size=$(du -sh "$dir" | cut -f1)
    mkdir -p "$TEST_DIR/.info"
    printf '%s\t%s\t%s\n' "$2" "$snaps" "$size" >"$TEST_DIR/.info/$1"
}

# copy_repo <from> <to>: plain copy of a built repo, password file included.
copy_repo() {
    force_remove "$TEST_DIR/repos/$2"
    cp -a "$TEST_DIR/repos/$1" "$TEST_DIR/repos/$2"
    if [[ -f $(password_file "$1") ]]; then
        cp -p "$(password_file "$1")" "$(password_file "$2")"
    else
        rm -f "$(password_file "$2")"
    fi
}

# ---- source trees ----

# Fixed times used for content (UTC, see TZ above).
readonly FILE_TIME='2024-03-01 12:00:00'
readonly DIR_TIME='2024-03-02 08:00:00'

# file <path> <iv> <size> [mode]: a seeded file with the standard mtime.
file() {
    mkdir -p "$(dirname "$1")"
    content "$2" "$3" >"$1"
    [[ -z ${4:-} ]] || chmod "$4" "$1"
    touch -d "$FILE_TIME" "$1"
}

# link <path> <target>: a symlink with the standard mtime (on the link).
link() {
    mkdir -p "$(dirname "$1")"
    ln -s -- "$2" "$1"
    touch -h -d "$FILE_TIME" "$1"
}

# content_names <dir>: odd but valid names (spec §10.2 "Names").
content_names() {
    local d=$1/names i
    mkdir -p "$d"
    for name in 'with space' $'caf\xc3\xa9-nfc' $'cafe\xcc\x81-nfd' $'\xf0\x9f\x98\x80-emoji' \
        '%41%' '#hash' 'q?mark' 'a&b' 'back\slash' 'co:lon' 'st*ar' '"dq"' "'sq'" \
        $'new\nline' $'tab\there' '-leading-dash' '.leading-dot' 'trailing space ' 'trailing.dot.' \
        '..foo' '...' 'Case.txt' 'case.txt' $'\xff\xfe-invalid-utf8'; do
        i=$((${i:-100} + 1))
        file "$d/$name" "$i" 17
    done
    file "$d/$(printf 'n%.0s' {1..251}).txt" 150 9
}

# content_symlinks <dir>: every symlink kind (spec §10.2 "Symlinks").
content_symlinks() {
    local d=$1/links
    mkdir -p "$d/dir"
    file "$d/target.txt" 200 42
    file "$d/dir/inner.txt" 201 7
    link "$d/relative" target.txt
    link "$d/to-dir" dir
    link "$d/up-and-down" ../links/target.txt
    link "$d/abs-inside" "$d/target.txt"
    link "$d/abs-outside" /etc/hostname
    link "$d/dangling" does-not-exist
    link "$d/chain" relative
    link "$d/self-loop" self-loop
    link "$d/loop-a" loop-b
    link "$d/loop-b" loop-a
    link "$d/escaping" ../../../../../../../../../../../../outside
    link "$d/long" "$(printf 'x%.0s' {1..1000})"
    link "$d/invalid-utf8" $'\xff\xfe-target'
}

# content_sizes <dir>: size boundaries, chunker boundaries (512 KiB min,
# 1 MiB avg, 8 MiB max), deduplication.
content_sizes() {
    local d=$1/sizes size i=300
    mkdir -p "$d"
    for size in 0 1 4095 4096 4097 524287 524288 524289; do
        file "$d/size-$size" $((i++)) "$size"
    done
    if ((!quick)); then
        for size in 8388607 8388608 8388609; do
            file "$d/size-$size" $((i++)) "$size"
        done
    fi
    file "$d/dedup-a" 350 200000
    cp -p "$d/dedup-a" "$d/dedup-b"
    { content 350 150000; content 351 50000; } >"$d/dedup-shared-prefix"
    touch -d "$FILE_TIME" "$d/dedup-shared-prefix"
}

# content_sparse <dir> <size>: a sparse file with data at a few offsets, and
# an all-hole file.
content_sparse() {
    local d=$1/sparse
    mkdir -p "$d"
    truncate -s "$2" "$d/sparse"
    for offset in 0 1048576 $(($2 / 2)); do
        content $((400 + offset % 7)) 4096 | dd of="$d/sparse" bs=4096 seek=$((offset / 4096)) conv=notrunc status=none
    done
    truncate -s 64M "$d/all-hole"
    touch -d "$FILE_TIME" "$d/sparse" "$d/all-hole"
}

# content_special <dir>: hard links, FIFO, socket, devices, modes, times,
# xattrs, empty dirs (spec §10.2).
content_special() {
    local d=$1/special
    mkdir -p "$d/hard/sub" "$d/empty/nested/deeper" "$d/modes"
    file "$d/hard/one" 500 1000
    ln "$d/hard/one" "$d/hard/two"
    ln "$d/hard/one" "$d/hard/sub/three"
    mkfifo "$d/fifo"
    touch -h -d "$FILE_TIME" "$d/fifo"
    if ((CAN[python3])); then
        python3 -c 'import socket, sys; socket.socket(socket.AF_UNIX).bind(sys.argv[1])' "$d/socket"
        touch -h -d "$FILE_TIME" "$d/socket"
    else
        skip socket "python3 missing"
    fi
    if ((CAN[mknod])); then
        mknod "$d/chardev" c 1 3
        mknod "$d/blockdev" b 7 0
    else
        skip devices "mknod not permitted"
    fi
    file "$d/modes/0644" 510 10 0644
    file "$d/modes/0600" 511 10 0600
    file "$d/modes/0755" 512 10 0755
    file "$d/modes/0700" 513 10 0700
    file "$d/modes/setuid" 514 10 4755
    file "$d/modes/setgid" 515 10 2755
    mkdir -p "$d/modes/sticky-dir" "$d/modes/dir-0555"
    chmod 1777 "$d/modes/sticky-dir"
    if ((!CAN[mode000])); then
        # Only when mode 000 doesn't block us (e.g. root); otherwise restic
        # couldn't read them (exit 3).
        file "$d/modes/0000" 516 10 0000
    fi
    file "$d/times/epoch" 520 3
    touch -d '@0' "$d/times/epoch"
    file "$d/times/pre-1970" 521 3
    touch -d '1969-07-20 20:17:40' "$d/times/pre-1970"
    file "$d/times/year-2100" 522 3
    touch -d '2100-01-01 00:00:00' "$d/times/year-2100"
    file "$d/times/nanoseconds" 523 3
    touch -d '2024-03-01 12:00:00.123456789' "$d/times/nanoseconds"
    if ((CAN[xattr])); then
        file "$d/xattr" 530 5
        setfattr -n user.kio_restic -v value "$d/xattr"
    else
        skip xattrs "user.* xattrs not supported here"
    fi
}

# finish_tree <dir>: directory times bottom-up after populating; read-only
# dirs last (they can't be touched into).
finish_tree() {
    find "$1" -depth -type d -exec touch -d "$DIR_TIME" {} +
    touch -d '2024-03-03 08:00:00' "$1"
    [[ ! -d $1/special/modes/dir-0555 ]] || chmod 0555 "$1/special/modes/dir-0555"
}

# tree_small: ~20 MiB with the content scenarios minus the large files.
tree_small() {
    local dir="$TEST_DIR/src/small"
    [[ -d $dir ]] && return 0
    mkdir -p "$dir/docs/nested" "$dir/empty"
    file "$dir/docs/a.bin" 1 4096
    file "$dir/docs/nested/b.bin" 2 100000
    printf 'hello restic\n' >"$dir/hello.txt"
    : >"$dir/zero-bytes"
    touch -d "$FILE_TIME" "$dir/hello.txt" "$dir/zero-bytes"
    content_names "$dir"
    content_symlinks "$dir"
    content_sizes "$dir"
    content_sparse "$dir" $((16 * 1048576))
    content_special "$dir"
    finish_tree "$dir"
}

# tree_tiny: a few KiB, for snapshot-heavy repos.
tree_tiny() {
    local dir="$TEST_DIR/src/tiny"
    [[ -d $dir ]] && return 0
    file "$dir/one.txt" 600 100
    file "$dir/sub/two.txt" 601 200
    finish_tree "$dir"
}

# tree_main: every content scenario. --quick keeps it near 150 MiB.
tree_main() {
    local dir="$TEST_DIR/src/main" i n big
    [[ -d $dir ]] && return 0
    mkdir -p "$dir"
    content_names "$dir"
    content_symlinks "$dir"
    content_sizes "$dir"
    content_special "$dir"
    content_sparse "$dir" $((1024 * 1048576))
    # Many small files of 0 B to 64 KiB in nested dirs.
    n=$((quick ? 300 : 3000))
    for ((i = 0; i < n; i++)); do
        file "$dir/many/d$((i % 10))/e$((i % 7))/f$i" $((1000 + i)) $(((i * 7919) % 65537))
    done
    big=$((quick ? 32 : 100))
    file "$dir/large/incompressible" 2000 $((big * 1048576))
    head -c $((big * 1048576)) /dev/zero | tr '\0' 'a' >"$dir/large/compressible"
    touch -d "$FILE_TIME" "$dir/large/compressible"
    if ((!quick)); then
        file "$dir/large/1g-incompressible" 2001 1073741824
        mkdir -p "$dir/100k"
        (cd "$dir/100k" && seq -f 'f%06g' 0 99999 | xargs touch -d "$FILE_TIME")
    fi
    finish_tree "$dir"
}

# ---- scenarios ----

build_nopw() {
    force_remove "$TEST_DIR/repos/nopw"
    rm -f "$(password_file nopw)"
    restic_for nopw init
    restic_for nopw backup --host host-a --tag small --time '2026-01-10 10:00:00' "$TEST_DIR/src/small"
    note_repo nopw "none	2	auto	default"
    write_oracles nopw
}

# write_oracles <repo>: restic's own view of the repo (spec §10.2
# "Oracles"): snapshots.json, plus ls-<short id>.json per snapshot.
write_oracles() {
    local repo=$1 out="$TEST_DIR/expected/$1" id
    mkdir -p "$out"
    restic_for "$repo" snapshots --json >"$out/snapshots.json"
    for id in $(jq -r '.[].short_id' "$out/snapshots.json"); do
        restic_for "$repo" ls --json "$id" >"$out/ls-$id.json"
    done
}

build_pw_v2_default() {
    # The main fixture: the main tree plus the snapshot metadata scenarios.
    local repo=pw-v2-default src=$TEST_DIR/src
    make_password "$repo"
    force_remove "$TEST_DIR/repos/$repo"
    restic_for "$repo" init --repository-version 2
    b() { restic_for "$repo" backup "$@"; }
    b --host host-a --tag a --tag b --time '2026-02-01 10:00:00' "$src/main"
    b --host host-b --tag b --time '2026-02-02 10:00:00' "$src/tiny"
    # The same second on different hosts and on the same host.
    b --host host-a --time '2026-02-03 10:00:00' "$src/tiny"
    b --host host-b --time '2026-02-03 10:00:00' "$src/tiny"
    b --host host-a --time '2026-02-03 10:00:00' --force "$src/tiny"
    # Odd hosts and tags (restic accepts them; none are empty).
    b --host '..' --tag 'a/b' --tag '..' --time '2026-02-04 10:00:00' "$src/tiny"
    b --host 'h/1' --tag 'h 2:x' --time '2026-02-04 11:00:00' "$src/tiny"
    b --host 'h 2:x' --tag $'\xc3\xbcnic\xc3\xb6de' --time '2026-02-04 12:00:00' "$src/tiny"
    b --host $'h\xc3\xb8st' --time '2026-02-04 13:00:00' "$src/tiny"
    # Several backup paths in one snapshot, and a single file.
    b --host host-a --time '2026-02-05 10:00:00' "$src/tiny" "$src/small/docs"
    b --host host-a --time '2026-02-05 11:00:00' "$src/small/hello.txt"
    # An incremental snapshot (parent: the first one).
    b --host host-a --tag a --tag b --time '2026-02-06 10:00:00' "$src/main"
    note_repo "$repo" "password	2	auto	16 MiB"
    write_oracles "$repo"
}

build_history() {
    # Five snapshots of a changing tree: add, modify, delete, rename, chmod.
    local repo=history dir=$TEST_DIR/src/history
    force_remove "$dir"
    cp -a "$TEST_DIR/src/tiny" "$dir"
    make_password "$repo"
    force_remove "$TEST_DIR/repos/$repo"
    restic_for "$repo" init
    b() { restic_for "$repo" backup --host history --time "$1" "$dir"; }
    b '2026-03-01 10:00:00'
    file "$dir/added.txt" 700 300
    b '2026-03-02 10:00:00'
    file "$dir/one.txt" 701 150
    b '2026-03-03 10:00:00'
    rm "$dir/sub/two.txt"
    b '2026-03-04 10:00:00'
    mv "$dir/added.txt" "$dir/renamed.txt"
    chmod 0600 "$dir/one.txt"
    b '2026-03-05 10:00:00'
    note_repo "$repo" "password	2	auto	default"
    write_oracles "$repo"
}

build_tz_offset() {
    # restic parses --time in local time and stores the offset: winter and
    # summer in Oslo give +01:00 and +02:00 (spec §4.3 "<T>").
    local repo=tz-offset
    make_password "$repo"
    force_remove "$TEST_DIR/repos/$repo"
    restic_for "$repo" init
    TZ=Europe/Oslo restic_for "$repo" backup --host oslo --time '2026-01-15 12:00:00' "$TEST_DIR/src/tiny"
    TZ=Europe/Oslo restic_for "$repo" backup --host oslo --time '2026-07-15 12:00:00' "$TEST_DIR/src/tiny"
    note_repo "$repo" "password	2	auto	default"
    write_oracles "$repo"
}

build_many_snapshots() {
    # About 500 snapshots on 5 hosts with 4 tags, every 50th sharing a second
    # with its predecessor (full runs only; M1d listing bound).
    if ((quick)); then
        skip many-snapshots "full runs only"
        return 0
    fi
    local repo=many-snapshots i base
    make_password "$repo"
    force_remove "$TEST_DIR/repos/$repo"
    restic_for "$repo" init
    base=$(date -u -d '2026-04-01 00:00:00' +%s)
    # One line per snapshot: host, tag, date, time. Every 50th snapshot reuses
    # its predecessor's minute.
    # shellcheck disable=SC2016 # $0.. are expanded by the inner bash.
    for ((i = 0; i < 500; i++)); do
        printf '%s %s %s\n' "$((i % 5))" "$((i % 4))" "$(date -u -d "@$((base + (i - i / 50) * 60))" '+%Y-%m-%d %H:%M:%S')"
    done | xargs -P 8 -L 1 bash -c '
        restic --repo "$0" --password-file "$1" --quiet backup --host "h$3" --tag "t$4" --time "$5 $6" "$2"
    ' "$TEST_DIR/repos/$repo" "$(password_file "$repo")" "$TEST_DIR/src/tiny"
    note_repo "$repo" "password	2	auto	default"
    restic_for "$repo" snapshots --json >"$TEST_DIR/expected/$repo-snapshots.json"
    mkdir -p "$TEST_DIR/expected/$repo"
    mv "$TEST_DIR/expected/$repo-snapshots.json" "$TEST_DIR/expected/$repo/snapshots.json"
}

# corrupt <repo> <data|tree|pack> <path below src/>: damages one blob in the
# latest snapshot
# (spec §10.2 "Corruption targeting") and writes expected/<repo>/affected.txt
# with lines "fail|ok<TAB>file|dir<TAB><hex of the raw snapshot path bytes>"
# (hex, since names may hold tabs, newlines and invalid UTF-8).
#   data: flip one byte inside the first data blob of the file;
#   tree: flip one byte inside the tree blob of the directory (never the root);
#   pack: delete the pack holding the file's first data blob.
corrupt() {
    local repo=$1 mode=$2 target=$3
    python3 - "$TEST_DIR/repos/$repo" "$(password_file "$repo")" "$TEST_DIR/expected/$repo" \
        "$TEST_DIR/src" "$mode" "$target" <<'PY'
import json, os, subprocess, sys

repo, pwfile, expected, src, mode, target = sys.argv[1:]

def restic(*args):
    return subprocess.run(["restic", "--repo", repo, "--password-file", pwfile, "--quiet", *args],
                          check=True, capture_output=True).stdout

snap = json.loads(open(os.path.join(expected, "snapshots.json")).read())[-1]
trees = {}
def tree(tid):
    if tid not in trees:
        trees[tid] = json.loads(restic("cat", "blob", tid))
    return trees[tid]

def unquote(name):
    """restic stores names Go-quoted without the quotes (node.go:174,196)."""
    out, i, s = bytearray(), 0, name
    simple = {"a": 7, "b": 8, "f": 12, "n": 10, "r": 13, "t": 9, "v": 11, "\\": 92, '"': 34, "'": 39}
    while i < len(s):
        c = s[i]
        if c != "\\":
            out += c.encode()
            i += 1
            continue
        e = s[i + 1]
        if e in simple:
            out.append(simple[e]); i += 2
        elif e == "x":
            out.append(int(s[i + 2:i + 4], 16)); i += 4
        elif e == "u":
            out += chr(int(s[i + 2:i + 6], 16)).encode(); i += 6
        elif e == "U":
            out += chr(int(s[i + 2:i + 10], 16)).encode(); i += 10
        else:
            raise ValueError(name)
    return bytes(out)

# Walk the whole snapshot: raw path bytes -> node.
nodes = {}
def walk(tid, path):
    for n in tree(tid)["nodes"] or []:
        p = path + b"/" + unquote(n["name"])
        nodes[p] = n
        if n["type"] == "dir":
            walk(n["subtree"], p)
walk(snap["tree"], b"")

where = {}
for idx in restic("list", "index").decode().split():
    for pack in json.loads(restic("cat", "index", idx))["packs"]:
        for blob in pack["blobs"]:
            where[blob["id"]] = (pack["id"], blob["offset"], blob["length"])

full = os.fsencode(src + "/" + target)
node = nodes[full]
files = {p: n for p, n in nodes.items() if n["type"] == "file" and n.get("content")}

def pack_path(pid):
    return os.path.join(repo, "data", pid[:2], pid)

def flip(blob_id):
    pid, offset, length = where[blob_id]
    path = pack_path(pid)
    os.chmod(path, 0o600)
    with open(path, "r+b") as f:
        f.seek(offset + length // 2)
        b = f.read(1)
        f.seek(offset + length // 2)
        f.write(bytes([b[0] ^ 0xFF]))
    os.chmod(path, 0o400)

lines = []
if mode == "data":
    blob = node["content"][0]
    flip(blob)
    for p, n in sorted(files.items()):
        lines.append(("fail" if blob in n["content"] else "ok", "file", p))
elif mode == "tree":
    flip(node["subtree"])
    lines.append(("fail", "dir", full))
    for p, n in sorted(files.items()):
        if not p.startswith(full + b"/"):
            lines.append(("ok", "file", p))
else:
    pid = where[node["content"][0]][0]
    os.chmod(pack_path(pid), 0o600)
    os.unlink(pack_path(pid))
    for p, n in sorted(files.items()):
        hit = any(where[b][0] == pid for b in n["content"])
        lines.append(("fail" if hit else "ok", "file", p))

with open(os.path.join(expected, "affected.txt"), "w") as f:
    for verdict, kind, path in lines:
        f.write(f"{verdict}\t{kind}\t{path.hex()}\n")
fails = sum(1 for l in lines if l[0] == "fail")
oks = sum(1 for l in lines if l[0] == "ok")
assert fails >= 1 and oks >= 1, (fails, oks)
PY
}

# corrupt_scenario <repo> <mode> <path> [backup args...]: a password repo with
# one snapshot of the small tree, then damaged.
corrupt_scenario() {
    local repo=$1 mode=$2 target=$3
    shift 3
    if ((!CAN[python3])); then
        skip "$repo" "python3 missing"
        return 0
    fi
    make_password "$repo"
    force_remove "$TEST_DIR/repos/$repo"
    restic_for "$repo" init
    restic_for "$repo" backup --host host-a --time '2026-01-13 10:00:00' "$@" "$TEST_DIR/src/small"
    write_oracles "$repo"
    note_repo "$repo" "password	2	auto	$mode"
    corrupt "$repo" "$mode" "small/$target"
}

build_corrupt_data() {
    corrupt_scenario corrupt-data data docs/nested/b.bin
}

build_corrupt_tree() {
    corrupt_scenario corrupt-tree tree docs/nested
}

build_missing_pack() {
    # Deterministic blast radius: a second snapshot backs up the small tree
    # again (its blobs dedup into the old packs) plus one new 6 MiB file,
    # whose blobs go into new packs. Deleting the pack of that file's first
    # blob breaks only files in that pack: the new file, never the small tree.
    local repo=missing-pack extra=$TEST_DIR/src/pack-extra
    if ((!CAN[python3])); then
        skip "$repo" "python3 missing"
        return 0
    fi
    force_remove "$extra"
    file "$extra/unique.bin" 900 $((6 * 1048576))
    make_password "$repo"
    force_remove "$TEST_DIR/repos/$repo"
    restic_for "$repo" init
    restic_for "$repo" backup --host host-a --time '2026-01-13 10:00:00' "$TEST_DIR/src/small"
    restic_for "$repo" backup --host host-a --time '2026-01-13 11:00:00' "$TEST_DIR/src/small" "$extra"
    write_oracles "$repo"
    note_repo "$repo" "password	2	auto	pack"
    corrupt "$repo" pack pack-extra/unique.bin
}

build_empty() {
    make_password empty
    force_remove "$TEST_DIR/repos/empty"
    restic_for empty init
    note_repo empty "password	2	auto	default"
}

build_nested() {
    # Its source contains a full copy of nopw: discovery must pick the outer
    # repo, never the inner copy (spec §4.2 rule 3).
    local src="$TEST_DIR/src/nested"
    force_remove "$src"
    mkdir -p "$src"
    cp -a "$TEST_DIR/src/small" "$src/small"
    cp -a "$TEST_DIR/repos/nopw" "$src/nopw-copy"
    make_password nested
    force_remove "$TEST_DIR/repos/nested"
    restic_for nested init
    restic_for nested backup --host host-a --time '2026-01-11 10:00:00' "$src"
    note_repo nested "password	2	auto	default"
}

# small_password_repo <name> <summary info> <init args...> -- <backup args...>:
# a password repo holding one snapshot of the small tree.
small_password_repo() {
    local name=$1 info=$2
    shift 2
    local init_args=()
    while (($#)) && [[ $1 != -- ]]; do
        init_args+=("$1")
        shift
    done
    shift
    make_password "$name"
    force_remove "$TEST_DIR/repos/$name"
    restic_for "$name" init "${init_args[@]}"
    restic_for "$name" backup --host host-a --tag small --time '2026-01-12 10:00:00' "$@" "$TEST_DIR/src/small"
    note_repo "$name" "$info"
    write_oracles "$name"
}

build_pw_v1() {
    small_password_repo pw-v1 "password	1	none	default" --repository-version 1 --
}

build_pw_v2_nocompress() {
    small_password_repo pw-v2-nocompress "password	2	off	default" --repository-version 2 -- --compression off
}

build_pw_v2_maxcompress() {
    small_password_repo pw-v2-maxcompress "password	2	max	default" --repository-version 2 -- --compression max
}

build_pack_min() {
    # 4 MiB is restic's MinPackSize (internal/repository/repository.go).
    small_password_repo pack-min "password	2	auto	4 MiB" --repository-version 2 -- --pack-size 4
}

build_multikey() {
    # Three keys; the second is removed again. Opening must search all key
    # files: passwords 1 and 3 work, password 2 doesn't.
    local repo=multikey second_id
    make_password "$repo"
    printf 'throwaway-multikey-second\n' >"$TEST_DIR/passwords/multikey-2.txt"
    printf 'throwaway-multikey-third\n' >"$TEST_DIR/passwords/multikey-3.txt"
    chmod 600 "$TEST_DIR/passwords/multikey-"{2,3}.txt
    force_remove "$TEST_DIR/repos/$repo"
    restic_for "$repo" init
    restic_for "$repo" key add --new-password-file "$TEST_DIR/passwords/multikey-2.txt"
    restic_for "$repo" key add --new-password-file "$TEST_DIR/passwords/multikey-3.txt"
    second_id=$(restic --repo "$TEST_DIR/repos/$repo" --password-file "$TEST_DIR/passwords/multikey-2.txt" \
        --quiet key list --json | jq -r '.[] | select(.current) | .id')
    restic_for "$repo" key remove "$second_id"
    restic_for "$repo" backup --host host-a --tag small --time '2026-01-12 11:00:00' "$TEST_DIR/src/small"
    note_repo "$repo" "password	2	auto	default"
    write_oracles "$repo"
}

build_readonly() {
    # A copy with every write bit removed (read-only media).
    copy_repo pw-v2-nocompress readonly
    note_repo readonly "password	2	off	default"
    chmod -R a-w "$TEST_DIR/repos/readonly"
}

# live_copy <repo>: a copy for `mutate` and manual refresh tests; the
# original stays untouched so its oracles remain valid.
live_copy() {
    copy_repo "$1" "live-$1"
    note_repo "live-$1" "$(cut -f1-4 "$TEST_DIR/.info/$1")"
}

build_live_nopw() {
    live_copy nopw
}

build_live_history() {
    live_copy history
}

build_stale_lock() {
    # A leftover exclusive lock (spec §10.2). Locks are encrypted, so let
    # restic write one: `key passwd` takes an exclusive lock and then blocks
    # reading the new password from a FIFO. Copy locks/* aside, kill it, and
    # put the lock back.
    local repo=stale-lock fifo pid i
    # An interrupted earlier run may have left its lock copy aside; it
    # would be copied in as a second, foreign lock.
    force_remove "$TEST_DIR/.stale-lock-aside"
    make_password "$repo"
    force_remove "$TEST_DIR/repos/$repo"
    restic_for "$repo" init
    restic_for "$repo" backup --host host-a --time '2026-01-14 10:00:00' "$TEST_DIR/src/tiny"
    # Oracles first: restic itself refuses to work once the lock is there.
    write_oracles "$repo"
    note_repo "$repo" "password	2	auto	default"
    fifo=$(mktemp -u "$TEST_DIR/.stale-lock-fifo.XXXXXX")
    mkfifo "$fifo"
    # Start restic itself in the background (not through a function, which
    # would background a subshell), so the kill below hits restic.
    restic --repo "$TEST_DIR/repos/$repo" --password-file "$(password_file "$repo")" --quiet \
        key passwd --new-password-file "$fifo" &
    pid=$!
    # Wait for a finished lock (64 hex characters), not the backend's
    # "<id>-tmp-<n>" file it is written through.
    local lock=""
    for ((i = 0; i < 200; i++)); do
        lock=$(find "$TEST_DIR/repos/$repo/locks" -type f -regextype posix-extended -regex '.*/[0-9a-f]{64}' -print -quit)
        [[ -n $lock ]] && break
        sleep 0.05
    done
    [[ -n $lock ]] || die "stale-lock: restic took no lock"
    mkdir -p "$TEST_DIR/.stale-lock-aside"
    cp -a "$lock" "$TEST_DIR/.stale-lock-aside/"
    # SIGKILL: restic gets no chance to remove its lock.
    kill -9 "$pid" 2>/dev/null || true
    wait "$pid" 2>/dev/null || true
    ! kill -0 "$pid" 2>/dev/null || die "stale-lock: restic is still running"
    rm -f "$fifo"
    # SIGKILL usually leaves the lock in place; restore it only if gone.
    cp -a -n "$TEST_DIR/.stale-lock-aside/." "$TEST_DIR/repos/$repo/locks/"
    rm -rf "$TEST_DIR/.stale-lock-aside"
    find "$TEST_DIR/repos/$repo/locks" -name '*-tmp-*' -delete
    [[ -f $lock ]] || die "stale-lock: the lock file was not restored"
}

build_noaccess() {
    if ((!CAN[mode000])); then
        skip noaccess "mode 000 does not block this user"
        return 0
    fi
    copy_repo nopw noaccess
    note_repo noaccess "none	2	auto	default"
    chmod 000 "$TEST_DIR/repos/noaccess/keys"
}

build_noaccess_root() {
    if ((!CAN[mode000])); then
        skip noaccess-root "mode 000 does not block this user"
        return 0
    fi
    copy_repo nopw noaccess-root
    note_repo noaccess-root "none	2	auto	default"
    chmod 000 "$TEST_DIR/repos/noaccess-root"
}

build_decoys() {
    local d="$TEST_DIR/decoys" key
    key=$(printf '%064d' 0 | tr 0 a)
    force_remove "$d"
    mkdir -p "$d"

    # Everything present, but keys/ is empty.
    mkdir -p "$d/empty-keys/"{keys,snapshots,data}
    content 10 155 >"$d/empty-keys/config"

    # A 20-byte text config plus valid-looking keys/.
    mkdir -p "$d/small-config/"{keys,snapshots,data}
    printf 'not a restic repo!\n\n' >"$d/small-config/config"
    content 11 400 >"$d/small-config/keys/$key"

    # A real repo with data/ removed.
    cp -a "$TEST_DIR/repos/nopw" "$d/no-data"
    rm -rf "$d/no-data/data"

    # Only a config file.
    mkdir -p "$d/config-only"
    content 12 155 >"$d/config-only/config"

    # A real repo reached through a symlinked parent: the URL keeps the
    # symlinked path.
    ln -s ../repos "$d/symlinked-parent"
}

# ---- manifests ----

# write_manifest <tree>: NUL-separated records of the source tree (spec §10.2),
# 9 fields each: raw relative path, type (f d l p s c b), size, mode (octal,
# 07777 bits), mtime in ns, link target bytes, sha256 (files), user.* xattrs
# ("name=value;..."), allocated 512-byte blocks (recorded, never compared).
write_manifest() {
    local tree=$1
    if ((!CAN[python3])); then
        skip "manifest-$tree" "python3 missing"
        return 0
    fi
    mkdir -p "$TEST_DIR/manifests"
    python3 - "$TEST_DIR/src/$tree" "$TEST_DIR/manifests/$tree.nul" <<'PY'
import hashlib, os, stat, sys

root, out = os.fsencode(sys.argv[1]), sys.argv[2]
TYPES = {stat.S_IFREG: b"f", stat.S_IFDIR: b"d", stat.S_IFLNK: b"l", stat.S_IFIFO: b"p",
         stat.S_IFSOCK: b"s", stat.S_IFCHR: b"c", stat.S_IFBLK: b"b"}
records = []
for dirpath, dirnames, filenames in os.walk(root):
    dirnames.sort()
    for name in sorted(dirnames + filenames):
        path = os.path.join(dirpath, name)
        st = os.lstat(path)
        kind = TYPES[stat.S_IFMT(st.st_mode)]
        link = os.readlink(path) if kind == b"l" else b""
        digest = b""
        if kind == b"f" and st.st_mode & 0o400:
            h = hashlib.sha256()
            with open(path, "rb") as f:
                for chunk in iter(lambda: f.read(1 << 20), b""):
                    h.update(chunk)
            digest = h.hexdigest().encode()
        xattrs = b""
        if kind in (b"f", b"d"):
            try:
                names = sorted(n for n in os.listxattr(path, follow_symlinks=False) if n.startswith("user."))
                xattrs = b";".join(n.encode() + b"=" + os.getxattr(path, n, follow_symlinks=False) for n in names)
            except OSError:
                pass
        rel = os.path.relpath(path, root)
        fields = [rel, kind, str(st.st_size).encode(), oct(stat.S_IMODE(st.st_mode))[2:].encode(),
                  str(st.st_mtime_ns).encode(), link, digest, xattrs, str(st.st_blocks).encode()]
        records.append(b"".join(f + b"\0" for f in fields))
with open(out, "wb") as f:
    f.write(b"".join(sorted(records)))
PY
}

# ---- env.sh, summary ----

write_env() {
    local env="$TEST_DIR/env.sh" repo name
    {
        printf '# Generated by tools/restic-test-setup.sh. Source this file.\n'
        printf 'export RESTICMOUNT_TEST_DIR=%q\n' "$TEST_DIR"
        for repo in "$TEST_DIR"/repos/*/; do
            name=$(basename "$repo")
            name=${name//-/_}
            printf 'export REPO_%s=%q\n' "${name^^}" "${repo%/}"
            printf 'export URL_%s=%q\n' "${name^^}" "restic://${repo%/}/"
            if [[ -f $(password_file "$(basename "$repo")") ]]; then
                printf 'export PASSWORD_FILE_%s=%q\n' "${name^^}" "$(password_file "$(basename "$repo")")"
            fi
        done
        printf 'export URL_REPOS_PARENT=%q\n' "restic://$TEST_DIR/repos/"
    } >"$env"
}

# Aligns tab-separated columns (like `column -t`, which Debian doesn't ship
# by default).
align_columns() {
    awk -F'\t' '
        { for (i = 1; i <= NF; i++) { cell[NR, i] = $i; if (length($i) > w[i]) w[i] = length($i) } n[NR] = NF }
        END { for (r = 1; r <= NR; r++) { line = ""; for (i = 1; i <= n[r]; i++) line = line sprintf(i < n[r] ? "%-" w[i] + 2 "s" : "%s", cell[r, i]); print line } }'
}

write_summary() {
    local summary="$TEST_DIR/summary.txt" name
    {
        printf 'repo\tpassword\tformat\tcompression\tpack size\tsnapshots\tsize\tstatus\n'
        for name in "${SCENARIOS[@]}"; do
            [[ $name == decoys ]] && continue
            if grep -q "^$name	" "$SKIPS_FILE" 2>/dev/null; then
                printf '%s\t-\t-\t-\t-\t-\t-\tskipped\n' "$name"
                continue
            fi
            [[ -f $TEST_DIR/.info/$name ]] || continue
            printf '%s\t%s\tbuilt\n' "$name" "$(cat "$TEST_DIR/.info/$name")"
        done
    } | align_columns >"$summary"
    cat "$summary" >&2
}

# ---- main ----

# run_phase <scenario...>: builds the scenarios in parallel (only the --only
# one, if given). Each scenario's output goes to .logs/<name>.log and is shown
# only when it fails.
run_phase() {
    local name pids=() names=() failed=0 i
    mkdir -p "$TEST_DIR/.logs"
    for name in "$@"; do
        [[ -z $only || $name == "$only" ]] || continue
        log "== $name"
        ("build_${name//-/_}") >"$TEST_DIR/.logs/$name.log" 2>&1 &
        pids+=($!)
        names+=("$name")
    done
    for i in "${!pids[@]}"; do
        if ! wait "${pids[$i]}"; then
            log "FAILED ${names[$i]}:"
            cat "$TEST_DIR/.logs/${names[$i]}.log" >&2
            failed=1
        elif grep -q '^SKIP' "$TEST_DIR/.logs/${names[$i]}.log"; then
            cat "$TEST_DIR/.logs/${names[$i]}.log" >&2
        fi
    done
    ((!failed)) || die "some scenarios failed"
}

stamp_value() {
    printf '%s %s %s\n' "$(sha256sum "$SCRIPT_PATH" | cut -d' ' -f1)" "$RESTIC_VERSION" "quick=$quick"
}

main() {
    local start=$SECONDS name
    mkdir -p "$TEST_DIR"/{repos,src,expected,passwords,cache}
    : >"$TEST_DIR/$MARKER"

    if [[ -z $only && $force -eq 0 && -f $TEST_DIR/stamp && $(cat "$TEST_DIR/stamp") == "$(stamp_value)" ]]; then
        log "test environment is up to date: $TEST_DIR (use --force to rebuild)"
        return 0
    fi
    if [[ -z $only ]]; then
        # A full (re)build starts from scratch, hidden entries included (e.g.
        # a left-over .stale-lock-aside), keeping the restic cache, the
        # marker and manual/, where hand-made test repos may live.
        for name in "$TEST_DIR"/* "$TEST_DIR"/.[!.]* "$TEST_DIR"/..?*; do
            [[ -e $name || -L $name ]] || continue # An unmatched glob.
            case ${name#"$TEST_DIR"/} in
            cache | manual | "$MARKER") ;;
            *) force_remove "$name" ;;
            esac
        done
        mkdir -p "$TEST_DIR"/{repos,src,expected,passwords}
    fi

    printf '%s\n' "$RESTIC_VERSION" >"$TEST_DIR/expected/restic-version.txt"
    if [[ -z $only ]]; then
        : >"$SKIPS_FILE"
    elif [[ -f $SKIPS_FILE ]]; then
        # Forget the old skip of the scenario being rebuilt.
        grep -v "^$only	" "$SKIPS_FILE" >"$SKIPS_FILE.tmp" || true
        mv "$SKIPS_FILE.tmp" "$SKIPS_FILE"
    fi
    probe_capabilities
    log "== source trees"
    tree_small
    tree_tiny
    tree_main
    for name in small tiny main; do
        write_manifest "$name"
    done

    run_phase "${PHASE1[@]}"
    run_phase "${PHASE2[@]}"

    write_env
    write_summary
    [[ -z $only ]] && stamp_value >"$TEST_DIR/stamp"
    log "done in $((SECONDS - start)) s, disk use: $(du -sh "$TEST_DIR" 2>/dev/null | cut -f1) ($TEST_DIR)"
}

# mutate live-<repo> add-snapshot|forget-prune|add-key: changes a live copy
# for refresh tests (spec §10.2).
mutate_live() {
    (($# == 2)) || die "usage: mutate live-<repo> add-snapshot|forget-prune|add-key"
    local repo=$1 action=$2
    [[ $repo == live-* && -d $TEST_DIR/repos/$repo ]] || die "no such live repo: $repo (see repos/live-*)"
    case $action in
    add-snapshot)
        restic_for "$repo" backup --host live --tag added "$TEST_DIR/src/tiny"
        ;;
    forget-prune)
        # Forget the oldest snapshot and repack, so blobs move between packs.
        local oldest
        oldest=$(restic_for "$repo" snapshots --json | jq -r 'sort_by(.time) | .[0].id')
        restic_for "$repo" forget "$oldest"
        restic_for "$repo" prune --max-unused 0
        ;;
    add-key)
        printf 'throwaway-%s-extra-key\n' "$repo" >"$TEST_DIR/passwords/$repo-extra.txt"
        chmod 600 "$TEST_DIR/passwords/$repo-extra.txt"
        restic_for "$repo" key add --new-password-file "$TEST_DIR/passwords/$repo-extra.txt"
        ;;
    *) die "unknown mutate action: $action" ;;
    esac
    restic_for "$repo" snapshots
}

if ((mutate)); then
    mutate_live "${mutate_args[@]}"
    exit 0
fi

main
