#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Builds the Fedora binary and source RPMs of dolphin-restic-mount from
# packaging/dolphin-restic-mount.spec into build/packages/rpm/ (never
# ~/rpmbuild), on this machine (Fedora 45). The source tarball is made with
# git archive from HEAD, or from the working tree's tracked files with --dirty.
#
# The version comes from the top-level CMakeLists.txt (packaging/version.sh).
# The release is --release N, else the newest %changelog entry's release if
# that entry is for this version, else 1. A %changelog entry is added to the
# generated spec when the newest one is for another version-release.
#
# Build dependencies: sudo dnf builddep packaging/dolphin-restic-mount.spec
# (after filling in the version, e.g. from build/packages/rpm/SPECS/).
#
# With --test, the RPM is then installed in a fresh fedora:45 podman
# container with restic, and packaging/smoke-test.sh mounts a repository
# through the installed daemon (needs podman and /dev/fuse).
#
# Usage: packaging/build-rpm.sh [--dirty] [--no-check] [--test] [--release N]

set -euo pipefail

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
template="$root/packaging/dolphin-restic-mount.spec"
top="$root/build/packages/rpm"
spec="$top/SPECS/dolphin-restic-mount.spec"
image=registry.fedoraproject.org/fedora:45
dirty=0
smoke=0
release=
rpm_args=()

while (($#)); do
    case $1 in
    --dirty) dirty=1 ;;
    --no-check) rpm_args+=(--nocheck) ;;
    --test) smoke=1 ;;
    --release)
        release=${2-}
        shift
        ;;
    --release=*) release=${1#--release=} ;;
    -h | --help)
        sed -n '4,22p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
        exit 0
        ;;
    *)
        echo "unknown option: $1" >&2
        exit 2
        ;;
    esac
    shift
done
if [[ -n $release && ! $release =~ ^[1-9][0-9]*$ ]]; then
    echo "error: --release needs a positive integer" >&2
    exit 2
fi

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

# The newest %changelog entry: "* Wed Nov 25 2026 Packager <mail> - 0.1.0-1".
newest=$(sed -n '/^%changelog$/,${/^\* /{p;q}}' "$template")
newest_evr=${newest##* - }
packager=$(sed -n 's/^\* [A-Z][a-z][a-z] [A-Z][a-z][a-z] [0-9][0-9]* [0-9]\{4\} \(.*\) - [^ ]*$/\1/p' <<<"$newest")
if [[ -z $newest || -z $packager ]]; then
    echo "error: no well-formed %changelog entry in $template" >&2
    exit 1
fi
if [[ -z $release ]]; then
    if [[ ${newest_evr%-*} == "$version" ]]; then release=${newest_evr##*-}; else release=1; fi
elif [[ ${newest_evr%-*} == "$version" ]] && ((release < ${newest_evr##*-})); then
    echo "error: release $release is older than the newest %changelog entry ($newest_evr)" >&2
    exit 1
fi

mkdir -p "$top/SOURCES" "$top/SPECS"
entry=
if [[ $newest_evr != "$version-$release" ]]; then
    if [[ ${newest_evr%-*} == "$version" ]]; then note="Rebuild"; else note="Update to $version"; fi
    entry="* $(LC_ALL=C date +'%a %b %d %Y') $packager - $version-$release
- $note
"
    echo "adding %changelog entry: $version-$release ($note)"
fi
entry=$entry awk -v version="$version" -v release="$release" '
    { gsub(/@VERSION@/, version); gsub(/@RELEASE@/, release); print }
    /^%changelog$/ && ENVIRON["entry"] != "" { print ENVIRON["entry"] }
' "$template" >"$spec"
name=$(rpmspec -q --qf '%{name}\n' --srpm "$spec")

git archive --format=tar.gz --prefix="$name-$version/" -o "$top/SOURCES/$name-$version.tar.gz" "$tree"

rpmbuild -ba "${rpm_args[@]}" --define "_topdir $top" "$spec"

rpm=$(find "$top/RPMS" -name "$name-$version-$release.*.rpm" ! -name '*debug*' -printf '%T@ %p\n' | sort -n | tail -1 | cut -d' ' -f2-)
[[ -n $rpm ]] || {
    echo "error: no $name-$version-$release RPM in $top/RPMS" >&2
    exit 1
}
# No builder paths (e.g. $HOME) in the shipped binaries.
for f in '*/dolphin-restic-mountd' '*/resticmountaction.so'; do
    leaks=$(rpm2cpio "$rpm" | cpio -i --quiet --to-stdout "$f" | strings -a | grep -c -- "$HOME" || true)
    ((leaks == 0)) || {
        echo "error: $f in $rpm contains $leaks strings with $HOME" >&2
        exit 1
    }
done

if ((smoke)); then
    # FUSE in a rootless container: /dev/fuse and CAP_SYS_ADMIN (which only
    # applies inside the container's user namespace).
    podman run --rm -i --device /dev/fuse --cap-add SYS_ADMIN \
        -v "$(dirname "$rpm"):/rpms:ro,Z" -v "$root/packaging/smoke-test.sh:/smoke-test.sh:ro,Z" \
        -e RPM="/rpms/$(basename "$rpm")" "$image" bash -euo pipefail -c '
        dnf install -y -q "$RPM" restic dbus-daemon dbus-tools >/dev/null
        bash /smoke-test.sh
    '
fi

echo
find "$top/RPMS" "$top/SRPMS" -name '*.rpm' -printf '%p\n'
