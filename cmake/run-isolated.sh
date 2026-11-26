#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later
#
# run-isolated.sh <command> [args...]
#
# Runs one test in an isolated environment: a fresh temporary HOME and XDG_*
# directories and a private D-Bus session. The environment is set *before*
# dbus-run-session starts the bus, because services the bus starts on demand
# inherit the bus daemon's environment, not the test's (an earlier experiment
# started a ksecretd with the real HOME that way). Afterwards every process
# still running with the temporary HOME is reported and killed, and the test
# fails if any process on the test bus ran with a different HOME.
#
# Pass-through variables (kept if set): RESTICMOUNT_TEST_DIR, RESTICMOUNT_RESTIC,
# ASAN_OPTIONS, UBSAN_OPTIONS, LSAN_OPTIONS, QT_LOGGING_RULES, GCOV_PREFIX,
# GCOV_PREFIX_STRIP, PATH.
#
# DOLPHIN_PLUGINS_TEST_DATA_DIRS replaces the system data directories
# (XDG_DATA_DIRS, default /usr/local/share:/usr/share) where those are not in
# /usr, e.g. the MIME database in a Nix build.

set -uo pipefail

if (($# < 1)); then
    echo "usage: run-isolated.sh <command> [args...]" >&2
    exit 2
fi

tmp=$(mktemp -d "${TMPDIR:-/tmp}/dolphin-plugins-test.XXXXXX") || exit 2
cleanup() {
    # Kill anything still running with our temporary HOME (bus-activated
    # services outlive dbus-run-session's child).
    local p
    for p in $(pgrep -u "$(id -u)" 2>/dev/null); do
        if tr '\0' '\n' 2>/dev/null <"/proc/$p/environ" | grep -qx "HOME=$tmp/home"; then
            kill "$p" 2>/dev/null
        fi
    done
    # FUSE mounts left below the test directory would make rm fail.
    grep -F " $tmp/" /proc/self/mountinfo 2>/dev/null | awk '{print $5}' | while read -r m; do
        fusermount3 -uz "$m" 2>/dev/null || fusermount -uz "$m" 2>/dev/null
    done
    chmod -R u+rwX "$tmp" 2>/dev/null
    rm -rf "$tmp"
}
trap cleanup EXIT

mkdir -p "$tmp"/{home,config,data,cache,state,runtime,dbus-services}
chmod 700 "$tmp/runtime"

# The bus only activates services from $tmp/dbus-services (tests may put a
# .service file there), never the system's: an installed copy of this project
# must not be started by the tests.
cat >"$tmp/session.conf" <<BUSCONF
<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN"
 "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig>
  <type>session</type>
  <keep_umask/>
  <listen>unix:dir=$tmp/runtime</listen>
  <auth>EXTERNAL</auth>
  <servicedir>$tmp/dbus-services</servicedir>
  <policy context="default">
    <allow send_destination="*" eavesdrop="true"/>
    <allow eavesdrop="true"/>
    <allow own="*"/>
  </policy>
</busconfig>
BUSCONF

passthrough=()
for v in RESTICMOUNT_TEST_DIR RESTICMOUNT_RESTIC ASAN_OPTIONS UBSAN_OPTIONS LSAN_OPTIONS \
    QT_LOGGING_RULES GCOV_PREFIX GCOV_PREFIX_STRIP; do
    if [[ -n ${!v+x} ]]; then
        passthrough+=("$v=${!v}")
    fi
done

# The child writes the PIDs of the bus's processes it can see to this file
# right before exiting, via the check below.
check="$tmp/check-bus.sh"
cat >"$check" <<'EOF'
#!/usr/bin/env bash
"$@"
rc=$?
bad=0
for p in $(pgrep -u "$(id -u)"); do
    env_file=/proc/$p/environ
    tr '\0' '\n' 2>/dev/null <"$env_file" | grep -qx "DBUS_SESSION_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS" || continue
    if ! tr '\0' '\n' 2>/dev/null <"$env_file" | grep -qx "HOME=$HOME"; then
        echo "isolation failure: process $p ($(tr '\0' ' ' </proc/$p/cmdline)) on the test bus has a different HOME" >&2
        bad=1
    fi
done
if ((bad)); then
    exit 99
fi
exit $rc
EOF
chmod +x "$check"

env -i \
    PATH="${PATH:-/usr/bin:/bin}" \
    HOME="$tmp/home" \
    XDG_CONFIG_HOME="$tmp/config" \
    XDG_DATA_HOME="$tmp/data" \
    XDG_CACHE_HOME="$tmp/cache" \
    XDG_STATE_HOME="$tmp/state" \
    XDG_RUNTIME_DIR="$tmp/runtime" \
    XDG_CONFIG_DIRS=/etc/xdg \
    XDG_DATA_DIRS="${DOLPHIN_PLUGINS_TEST_DATA_DIRS:-/usr/local/share:/usr/share}" \
    LANG=C.UTF-8 \
    QT_QPA_PLATFORM=offscreen \
    KDE_FULL_SESSION=true \
    XDG_CURRENT_DESKTOP=KDE \
    TEST_TMP="$tmp" \
    DBUS_TEST_SERVICE_DIR="$tmp/dbus-services" \
    "${passthrough[@]}" \
    dbus-run-session --config-file="$tmp/session.conf" -- "$BASH" "$check" "$@"
