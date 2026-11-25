#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later
#
# daemon_activation_test.sh <daemon binary>
#
# End to end with the real dolphin-restic-mountd (main.cpp's wiring), real
# restic and real FUSE: the daemon is started by D-Bus activation on the
# private test bus (run-isolated.sh's service directory), mounts the "nopw"
# fixture repository, lists and unmounts it, then quits by itself; a second
# run checks the hardening and that SIGTERM (logout) unmounts cleanly.
# Exit 77 (skipped) without restic, fusermount3, /dev/fuse or the fixtures.

set -uo pipefail
daemon=$1
: "${DBUS_TEST_SERVICE_DIR:?run me through run-isolated.sh}"
repo=${RESTICMOUNT_TEST_DIR:-}/repos/nopw
if ! command -v restic >/dev/null || ! command -v fusermount3 >/dev/null || [[ ! -w /dev/fuse || ! -f $repo/config ]]; then
    echo "skipping: needs restic, fusermount3, /dev/fuse and the fixtures" >&2
    exit 77
fi

fail() {
    echo "FAIL: $*" >&2
    exit 1
}
dest=org.kde.DolphinResticMount
call() {
    dbus-send --session --print-reply --reply-timeout=60000 --dest=$dest /org/kde/DolphinResticMount "org.kde.DolphinResticMount.$1" "${@:2}" 2>&1
}
running() {
    dbus-send --session --print-reply --dest=org.freedesktop.DBus /org/freedesktop/DBus org.freedesktop.DBus.NameHasOwner string:$dest 2>/dev/null | grep -q "boolean true"
}
mounted() {
    grep -qF " $1 " /proc/self/mountinfo
}

cat >"$XDG_CONFIG_HOME/dolphin-resticmountrc" <<EOF
[Mount]
OpenAfterMount=false
EOF
cat >"$DBUS_TEST_SERVICE_DIR/$dest.service" <<EOF
[D-BUS Service]
Name=$dest
Exec=$daemon
EOF

# 1. Activation, mount, list, unmount, quit when idle.
running && fail "daemon running before the first call"
out=$(call Mount string:"$repo" string: string:) || fail "Mount: $out"
mp=$(echo "$out" | sed -n 's/^ *string "\(.*\)"$/\1/p')
[[ $mp == "$XDG_RUNTIME_DIR/dolphin-restic-mount/nopw-"* ]] || fail "unexpected mount point: $out"
mounted "$mp" || fail "not mounted: $mp"
ls "$mp/snapshots" >/dev/null || fail "can't list the mount"
grep -q '"mounted"' "$XDG_RUNTIME_DIR/dolphin-restic-mount/mounts.json" || fail "state file not written"
call ListMounts | grep -qF "$mp" || fail "ListMounts doesn't list $mp"
out=$(call Mount string:"$repo" string: string:)
grep -q "Error.AlreadyMounted" <<<"$out" || fail "second Mount: $out"
# A second daemon started by hand (e.g. to watch its log) must leave the
# running one's mounts alone and exit (review finding 2: it unmounted them).
timeout 30 "$daemon" >/dev/null 2>&1
[[ $? == 1 ]] || fail "a second daemon didn't exit with 'already running'"
mounted "$mp" || fail "a second daemon unmounted the first one's mount"
grep -q '"mounted"' "$XDG_RUNTIME_DIR/dolphin-restic-mount/mounts.json" || fail "a second daemon emptied the state file"
call ListMounts | grep -qF "$mp" || fail "the first daemon lost its mount"
out=$(call Unmount string:"$mp" string: string:) || fail "Unmount: $out"
mounted "$mp" && fail "still mounted after Unmount"
[[ -e $mp ]] && fail "mount point not removed"
for _ in $(seq 1 150); do
    running || break
    sleep 0.1
done
running && fail "daemon didn't quit after the last unmount"

# 2. Hardening, and SIGTERM (logout) unmounts everything cleanly.
locks_before=$(ls "$repo/locks")
out=$(call Mount string:"$repo" string: string:) || fail "Mount after restart: $out"
pid=$(dbus-send --session --print-reply --dest=org.freedesktop.DBus /org/freedesktop/DBus \
    org.freedesktop.DBus.GetConnectionUnixProcessID string:$dest | awk '/uint32/ {print $2}')
[[ -n $pid ]] || fail "no daemon pid"
# A non-dumpable process's /proc/<pid>/* files belong to root (PR_SET_DUMPABLE 0).
[[ $(stat -c %u /proc/"$pid"/status) == 0 ]] || fail "daemon is dumpable"
kill -TERM "$pid"
for _ in $(seq 1 150); do
    kill -0 "$pid" 2>/dev/null || break
    sleep 0.1
done
kill -0 "$pid" 2>/dev/null && fail "daemon didn't exit on SIGTERM"
mounted "$mp" && fail "SIGTERM left the repository mounted"
[[ $(ls "$repo/locks") == "$locks_before" ]] || fail "restic left a lock in the repository"
echo "PASS"
