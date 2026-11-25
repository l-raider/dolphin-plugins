#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later
#
# A fake restic for the daemon tests. Behaviour comes from files in
# $FAKERESTIC_CONTROL:
#   password   the repository password (missing: no password)
#   mode       ok (default) | fail | locked | readonly | missing | crash | hang | ignoreint | slow
#              | loading (never mounts; SIGINT writes "interrupted" and exits,
#                like restic removing its lock) | loading-stubborn (ignores SIGINT)
#   busy       if present, SIGINT can't unmount (like restic on a busy mount)
#   version    output of `restic version`
# and it writes:
#   mountinfo  the fake mount table: a line is added when "mounted", removed on SIGINT
#   calls      one line of arguments per run
#   env        the RESTIC_* variables it saw
#   stdin      the password it read
set -u
if [[ ${1:-} == version ]]; then
    cat "${FAKERESTIC_CONTROL:-/nonexistent}/version" 2>/dev/null || echo "restic 0.19.1 compiled with go1.27 on linux/amd64"
    exit 0
fi
ctl=${FAKERESTIC_CONTROL:?}
echo "$*" >>"$ctl/calls"
env | grep '^RESTIC_' | sort >"$ctl/env"

nopw=0 nolock=0 mp=""
args=("$@")
for ((i = 0; i < ${#args[@]}; i++)); do
    case ${args[i]} in
    --insecure-no-password) nopw=1 ;;
    --no-lock) nolock=1 ;;
    --) mp=${args[i + 1]} ;;
    esac
done

haspw=0 expected=""
if [[ -f $ctl/password ]]; then
    haspw=1
    expected=$(cat "$ctl/password")
fi
if ((nopw)); then
    if ((haspw)); then
        echo "Fatal: wrong password or no key found" >&2
        exit 12
    fi
else
    IFS= read -r got || got=""
    printf '%s' "$got" >"$ctl/stdin"
    if ((!haspw)) || [[ $got != "$expected" ]]; then
        echo "Fatal: wrong password or no key found" >&2
        exit 12
    fi
fi

mode=$(cat "$ctl/mode" 2>/dev/null || echo ok)
if [[ $mode == readonly && $nolock == 0 ]]; then
    echo "unable to create lock in backend: open /r/locks/x: permission denied" >&2
    exit 1
fi
if [[ $mode == locked && $nolock == 0 ]]; then
    echo "Fatal: unable to create lock in backend: repository is already locked" >&2
    exit 11
fi
case $mode in
fail)
    echo "Fatal: repository damaged" >&2
    exit 1
    ;;
missing) exit 10 ;;
crash) kill -SEGV $$ ;;
hang) exec sleep 600 ;;
loading | loading-stubborn)
    if [[ $mode == loading ]]; then
        trap 'touch "$ctl/interrupted"; exit 130' INT
    else
        trap '' INT
    fi
    while :; do
        sleep 0.05
    done
    ;;
slow) sleep 0.5 ;;
esac

# Like the kernel (and fusermount3): the mount is recorded under the
# resolved path, not the one given.
mp=$(realpath -m -- "$mp")
esc=${mp// /\\040}
line="99 1 0:99 / $esc ro,nosuid,nodev - fuse restic:1234 ro"
echo "$line" >>"$ctl/mountinfo"
remove() {
    grep -vxF -- "$line" "$ctl/mountinfo" >"$ctl/mountinfo.new"
    mv "$ctl/mountinfo.new" "$ctl/mountinfo"
}
if [[ $mode == ignoreint ]]; then
    trap '' INT
else
    trap 'if [[ -f $ctl/busy ]]; then echo "unable to umount: busy" >&2; else remove; fi; exit 0' INT
fi
trap 'exit 143' TERM
while :; do
    sleep 0.05
done
