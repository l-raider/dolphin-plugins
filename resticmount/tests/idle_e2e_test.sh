#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later
#
# idle_e2e_test.sh <daemon binary>
#
# Idle unmount end to end, on real time: the real dolphin-restic-mountd
# (D-Bus activation), real restic + FUSE, a real (offscreen) Dolphin, with
# TimeoutMinutes=1 and the default CheckIntervalSeconds=60:
# 1. nothing uses the mount: it is unmounted about a minute after mounting
#    (the warning is due at once; the unmount must follow at the deadline,
#    not a whole check interval later);
# 2. Dolphin shows a folder deep inside the mount: it stays mounted; once
#    Dolphin is closed it is unmounted about a minute later.
# Exit 77 (skipped) without restic, fusermount3, /dev/fuse, dolphin or the
# fixtures. Takes about four minutes.

set -uo pipefail
daemon=$1
: "${DBUS_TEST_SERVICE_DIR:?run me through run-isolated.sh}"
repo=${RESTICMOUNT_TEST_DIR:-}/repos/nopw
if ! command -v restic >/dev/null || ! command -v fusermount3 >/dev/null || ! command -v dolphin >/dev/null \
    || [[ ! -w /dev/fuse || ! -f $repo/config ]]; then
    echo "skipping: needs restic, fusermount3, dolphin, /dev/fuse and the fixtures" >&2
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
mounted() {
    grep -qF " $1 " /proc/self/mountinfo
}
mount_repo() {
    local out
    out=$(call Mount string:"$repo" string: string:) || fail "Mount: $out"
    sed -n 's/^ *string "\(.*\)"$/\1/p' <<<"$out"
}
# Seconds until $1 is no longer mounted (gives up after $2 s).
seconds_until_unmounted() {
    local mp=$1 limit=$2 start=$SECONDS
    while mounted "$mp"; do
        ((SECONDS - start > limit)) && { echo -1; return; }
        sleep 1
    done
    echo $((SECONDS - start))
}

cat >"$XDG_CONFIG_HOME/dolphin-resticmountrc" <<EOF
[Mount]
OpenAfterMount=false
[Idle]
TimeoutMinutes=1
CheckIntervalSeconds=60
EOF
cat >"$DBUS_TEST_SERVICE_DIR/$dest.service" <<EOF
[D-BUS Service]
Name=$dest
Exec=$daemon
EOF

# 1. Unused: unmounted at the one-minute deadline, not a check later.
mp=$(mount_repo)
mounted "$mp" || fail "not mounted"
t=$(seconds_until_unmounted "$mp" 150)
echo "unused mount: unmounted after ${t}s"
((t >= 50 && t <= 75)) || fail "unused mount unmounted after ${t}s, expected about 60s"

# 2. Dolphin showing a deep folder keeps it; closing Dolphin lets it go.
mp=$(mount_repo)
deep=$(find "$mp/snapshots/latest/" -mindepth 3 -maxdepth 3 -type d | head -1)
[[ -n $deep ]] || fail "no folder inside the mount"
dolphin --new-window "$deep" >/dev/null 2>&1 &
viewer=$!
sleep 100
mounted "$mp" || fail "unmounted while Dolphin showed it"
echo "viewed mount: still mounted after 100s with Dolphin open"
kill "$viewer"
wait "$viewer" 2>/dev/null
t=$(seconds_until_unmounted "$mp" 150)
echo "after closing Dolphin: unmounted after ${t}s"
# Idle since Dolphin closed: up to one check interval to notice, then the
# one-minute timeout counted from the last check that saw it in use.
((t >= 0 && t <= 125)) || fail "not unmounted within 125s after Dolphin closed (${t}s)"
echo "PASS"
