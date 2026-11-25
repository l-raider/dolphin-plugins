#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Smoke test of an installed dolphin-restic-mount package, run inside a fresh
# container by build-rpm.sh / build-deb.sh --test (after installing the
# package, restic and dbus). Needs the container started with /dev/fuse.
#
# Checks: the plugin and the daemon resolve all their libraries; the D-Bus
# service file points at the installed daemon; D-Bus activation starts it,
# and it mounts a real restic repository through FUSE, lists it, unmounts it
# and quits when idle.

set -euo pipefail

fail() {
    echo "SMOKE TEST FAILED: $*" >&2
    exit 1
}

service=$(find /usr/share/dbus-1/services -name org.kde.DolphinResticMount.service)
[[ -n $service ]] || fail "no D-Bus service file"
daemon=$(sed -n 's/^Exec=//p' "$service")
[[ -x $daemon ]] || fail "service Exec is not an installed program: $daemon"
plugin=$(find /usr/lib* -path '*/plugins/kf6/kfileitemaction/resticmountaction.so' | head -1)
[[ -n $plugin ]] || fail "plugin not installed"
for f in "$daemon" "$plugin"; do
    missing=$(ldd "$f" | grep "not found" || true)
    [[ -z $missing ]] || fail "$f: $missing"
done
echo "installed: $daemon, $plugin"

# A repository without a password, as a normal user would have one.
mkdir -p /data/docs && printf 'hello from restic\n' >/data/docs/hello.txt
restic init --repo /repo --insecure-no-password -q
restic backup --repo /repo --insecure-no-password -q --host smoke /data

export QT_QPA_PLATFORM=offscreen XDG_RUNTIME_DIR=/run/smoke
mkdir -p -m 700 "$XDG_RUNTIME_DIR" ~/.config
# No wallet service in the container: don't wait for one.
printf '[Wallet]\nEnabled=false\n' >~/.config/kwalletrc
printf '[Mount]\nOpenAfterMount=false\n' >~/.config/dolphin-resticmountrc

# Output to files, not $(...): the daemon outlives dbus-send and would keep a
# captured pipe open.
cat >/tmp/session.sh <<'EOF'
set -euo pipefail
call() {
    dbus-send --session --print-reply --reply-timeout=60000 --dest=org.kde.DolphinResticMount \
        /org/kde/DolphinResticMount "org.kde.DolphinResticMount.$1" "${@:2}"
}
call Mount string:/repo string: string: >/tmp/mount.txt
mp=$(sed -n 's/^ *string "\(.*\)"$/\1/p' /tmp/mount.txt)
[[ -n $mp ]] || { echo "Mount returned: $(cat /tmp/mount.txt)"; exit 1; }
grep -qF " $mp " /proc/self/mountinfo || { echo "not in the mount table: $mp"; exit 1; }
[[ $(cat "$mp/snapshots/latest/data/docs/hello.txt") == "hello from restic" ]] || { echo "can't read through the mount"; exit 1; }
call ListMounts | grep -qF "$mp" || { echo "ListMounts doesn't list $mp"; exit 1; }
call Unmount string:"$mp" string: string: >/dev/null
grep -qF " $mp " /proc/self/mountinfo && { echo "still mounted"; exit 1; }
echo "mounted, read and unmounted $mp"
EOF
timeout 180 dbus-run-session -- bash /tmp/session.sh >/tmp/session.log 2>&1 || {
    cat /tmp/session.log
    fail "D-Bus session test"
}
cat /tmp/session.log
echo "SMOKE TEST PASSED"
