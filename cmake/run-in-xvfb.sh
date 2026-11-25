#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later
#
# run-in-xvfb.sh <command> [args...]
#
# Runs a test as an X11 client of a virtual X server (Xvfb), so X11-only code
# runs for real. Meant to run inside run-isolated.sh. Exit code 77 (skipped)
# when xvfb-run is missing.

set -uo pipefail

if ! command -v xvfb-run >/dev/null; then
    echo "xvfb-run not found: skipping the X11 run" >&2
    exit 77
fi
unset WAYLAND_DISPLAY
export QT_QPA_PLATFORM=xcb
exec xvfb-run --auto-servernum --server-args="-screen 0 1024x768x24" "$@"
