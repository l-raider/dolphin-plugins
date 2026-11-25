#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later
#
# run-in-kwin.sh <command> [args...]
#
# Runs a test as a Wayland client of a headless KWin (kwin_wayland
# --virtual), so Wayland-only code (xdg-foreign export, activation tokens)
# runs for real. Meant to run inside run-isolated.sh (private bus, temporary
# XDG_RUNTIME_DIR). Exit code 77 (skipped) when kwin_wayland is missing.

set -uo pipefail

if ! command -v kwin_wayland >/dev/null; then
    echo "kwin_wayland not found: skipping the Wayland run" >&2
    exit 77
fi

socket="wl-test-$$"
rcfile=$(mktemp "${TMPDIR:-/tmp}/kwin-rc.XXXXXX")
cmd=$(printf '%q ' "$@")
unset QT_QPA_PLATFORM
kwin_wayland --virtual --no-lockscreen --no-global-shortcuts --socket "$socket" --width 1024 --height 768 \
    --exit-with-session "/bin/bash -c 'QT_QPA_PLATFORM=wayland WAYLAND_DISPLAY=$socket $cmd; echo \$? > $rcfile'" \
    2> >(grep -v -E '^(kwin_|qt\.|libinput|No backend|Failed to|QML|The X11)' >&2)
kwin_rc=$?
rc=$(cat "$rcfile" 2>/dev/null)
rm -f "$rcfile"
if [[ -z $rc ]]; then
    echo "kwin_wayland exited ($kwin_rc) before the test finished" >&2
    exit 1
fi
exit "$rc"
