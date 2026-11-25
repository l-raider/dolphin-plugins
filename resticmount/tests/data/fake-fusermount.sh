#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later
#
# A fake fusermount3 for the daemon tests: `-u|-uz -- <mount point>` removes
# the mount point's line from $FAKERESTIC_CONTROL/mountinfo and logs the call
# to fusermount. Files: fusermount-fail (exit 1), fusermount-hang (sleep).
set -u
ctl=${FAKERESTIC_CONTROL:?}
echo "$*" >>"$ctl/fusermount"
[[ -f $ctl/fusermount-hang ]] && exec sleep 600
[[ -f $ctl/fusermount-fail ]] && exit 1
mp=${3:?}
# Like the kernel (and fusermount3): the mount is recorded under the
# resolved path, not the one given.
mp=$(realpath -m -- "$mp")
esc=${mp// /\\040}
touch "$ctl/mountinfo"
grep -v -- " $esc ro" "$ctl/mountinfo" >"$ctl/mountinfo.new"
mv "$ctl/mountinfo.new" "$ctl/mountinfo"
exit 0
