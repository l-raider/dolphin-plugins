#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Builds the Debian 13 (trixie) package of dolphin-restic-mount in a clean
# debian:13 podman container and writes the .deb files to
# build/packages/deb/. The source is git archive of HEAD, or of the working
# tree's tracked files with --dirty; packaging/debian/ becomes debian/.
# Debian 13 ships the project's floor versions (KF 6.13, Qt 6.8), so this
# build also checks that nothing newer is used.
#
# The package is built as an unprivileged user (Rules-Requires-Root: no), and
# its unit tests run as part of the build. The version comes from the
# top-level CMakeLists.txt (packaging/version.sh); when the newest
# debian/changelog entry is for another version, an entry is added to the
# container's copy (the repository's file is unchanged).
#
# With --test, the .deb is then installed in a second, fresh debian:13
# container with Debian's restic, and packaging/smoke-test.sh mounts a
# repository through the installed daemon (needs /dev/fuse).
#
# Needs podman and network access (Debian packages).
#
# Usage: packaging/build-deb.sh [--dirty] [--no-check] [--test] [image]

set -euo pipefail

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
out="$root/build/packages/deb"
image=docker.io/library/debian:13
dirty=0
smoke=0
build_options=

for arg in "$@"; do
    case $arg in
    --dirty) dirty=1 ;;
    --no-check) build_options=nocheck ;;
    --test) smoke=1 ;;
    -h | --help)
        sed -n '4,24p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
        exit 0
        ;;
    -*)
        echo "unknown option: $arg" >&2
        exit 2
        ;;
    *) image=$arg ;;
    esac
done

cd "$root"
tree=HEAD
if [[ -n $(git status --porcelain --untracked-files=no) ]]; then
    if ((dirty)); then
        # A commit object for the tracked working-tree changes (untracked
        # files are not included).
        tree=$(git stash create)
    else
        echo "error: uncommitted changes; commit them or pass --dirty" >&2
        exit 1
    fi
fi
version=$("$root/packaging/version.sh")
mkdir -p "$out"

git archive --format=tar "$tree" | podman run --rm -i -v "$out:/out:Z" \
    -e VERSION="$version" -e DEB_BUILD_OPTIONS="$build_options" "$image" bash -euo pipefail -c '
    export DEBIAN_FRONTEND=noninteractive
    apt-get update -qq
    apt-get install -y -qq --no-install-recommends build-essential dpkg-dev debhelper >/dev/null
    useradd --create-home builder
    # dpkg-buildpackage writes the .debs next to the source tree: a parent
    # directory the unprivileged builder owns.
    mkdir -p /build/src && tar -x -C /build/src
    cp -a /build/src/packaging/debian /build/src/debian
    cd /build/src
    if [[ $(dpkg-parsechangelog -S Version) != "$VERSION" ]]; then
        echo "adding debian/changelog entry: $VERSION"
        {
            printf "%s (%s) %s; urgency=medium\n\n  * Update to %s.\n\n -- %s  %s\n\n" \
                "$(dpkg-parsechangelog -S Source)" "$VERSION" "$(dpkg-parsechangelog -S Distribution)" \
                "$VERSION" "$(sed -n "s/^Maintainer: //p" debian/control)" "$(date -R)"
            cat debian/changelog
        } > debian/changelog.new
        mv debian/changelog.new debian/changelog
    fi
    apt-get build-dep -y -qq ./ >/dev/null
    chown -R builder: /build
    runuser -u builder -- env DEB_BUILD_OPTIONS="$DEB_BUILD_OPTIONS" dpkg-buildpackage -us -uc -b
    cp /build/*.deb /out/
'

deb=$(find "$out" -maxdepth 1 -name "dolphin-restic-mount_${version}_*.deb" ! -name '*dbgsym*' -printf '%T@ %p\n' | sort -n | tail -1 | cut -d' ' -f2-)
[[ -n $deb ]] || {
    echo "error: no dolphin-restic-mount_${version} .deb in $out" >&2
    exit 1
}
echo "built: $deb"

if ((smoke)); then
    # FUSE in a rootless container: /dev/fuse and CAP_SYS_ADMIN (which only
    # applies inside the container's user namespace).
    podman run --rm -i --device /dev/fuse --cap-add SYS_ADMIN \
        -v "$out:/out:ro,Z" -v "$root/packaging/smoke-test.sh:/smoke-test.sh:ro,Z" \
        -e DEB="/out/$(basename "$deb")" "$image" bash -euo pipefail -c '
        export DEBIAN_FRONTEND=noninteractive
        apt-get update -qq
        apt-get install -y -qq --no-install-recommends "$DEB" restic dbus-daemon dbus-bin >/dev/null
        bash /smoke-test.sh
    '
fi

echo
find "$out" -maxdepth 1 -name '*.deb' -printf '%p\n'
