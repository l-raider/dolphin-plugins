# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Template: packaging/build-rpm.sh fills in @VERSION@ and @RELEASE@.

Name:           dolphin-restic-mount
Version:        @VERSION@
Release:        @RELEASE@%{?dist}
Summary:        Mount restic repositories from Dolphin's context menu
License:        GPL-3.0-or-later
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake
BuildRequires:  extra-cmake-modules
BuildRequires:  gcc-c++
BuildRequires:  gettext
BuildRequires:  kf6-rpm-macros
BuildRequires:  cmake(Qt6Core)
BuildRequires:  cmake(Qt6DBus)
BuildRequires:  cmake(Qt6Gui)
BuildRequires:  cmake(Qt6Test)
BuildRequires:  cmake(Qt6Widgets)
BuildRequires:  cmake(KF6Config)
BuildRequires:  cmake(KF6ConfigWidgets)
BuildRequires:  cmake(KF6CoreAddons)
BuildRequires:  cmake(KF6I18n)
BuildRequires:  cmake(KF6KIO)
BuildRequires:  cmake(KF6Notifications)
BuildRequires:  cmake(KF6StatusNotifierItem)
BuildRequires:  cmake(KF6Wallet)
BuildRequires:  cmake(KF6WidgetsAddons)
BuildRequires:  cmake(KF6WindowSystem)
# The tests run in a private D-Bus session (cmake/run-isolated.sh).
BuildRequires:  dbus-daemon
BuildRequires:  procps-ng

Requires:       dolphin
Requires:       restic >= 0.17.0
Requires:       fuse3
Requires:       kf6-filesystem
# Network locations (smb://, sftp://, …) are used through kio-fuse.
Recommends:     kio-fuse

%description
Adds "Mount restic repository", "Open mounted repository" and "Unmount
restic repository" to Dolphin's context menu for restic repositories in
local folders and, through kio-fuse, on network locations.
A helper started on demand over D-Bus (dolphin-restic-mountd) runs
"restic mount", asks for the password (optionally remembered in KWallet),
shows a tray icon while repositories are mounted and unmounts unused ones.

%prep
%autosetup -p1

%build
%cmake_kf6 -DBUILD_RESTICMOUNT=ON -DDOLPHIN_PLUGINS_WERROR=OFF -DBUILD_TESTING=ON
%cmake_build

%install
%cmake_install
%find_lang dolphin_resticmount

%check
# Unit tests only: the integration tests need FUSE and restic, the plugin's
# Wayland/X11 runs need KWin and Xvfb.
%ctest -- -L unit -LE "wayland|x11"

%files -f dolphin_resticmount.lang
%license LICENSE
%doc resticmount/README.md
%{_kf6_qtplugindir}/kf6/kfileitemaction/resticmountaction.so
%{_libexecdir}/dolphin-restic-mountd
%{_datadir}/dbus-1/services/org.kde.DolphinResticMount.service
%{_kf6_datadir}/knotifications6/dolphin-restic-mount.notifyrc
%{_kf6_datadir}/config.kcfg/resticmountsettings.kcfg

%changelog
* Thu Nov 26 2026 lraider <lraider@lraider.eu> - 0.4.0-1
- Translated into KDE's languages (91 catalogs)
- The settings dialog runs restic only when the dialog opens, after Browse or Defaults, on leaving the restic field and on OK, instead of on every change (typing no longer runs half-typed paths or freezes the dialog)
- NixOS package: pkgs.kdePackages.dolphin-restic-mount (nix/overlay.nix)

* Thu Nov 26 2026 lraider <lraider@lraider.eu> - 0.3.2-1
- "Mount without Lock" in the locked notification works as long as the notification is shown (the daemon quit after 5 seconds)
- Other programs saving their settings in ~/.config no longer delay the idle check (a mount in use could be unmounted early)
- A request arriving while the idle daemon quits is handled instead of failing with "service could not be reached"

* Wed Nov 25 2026 lraider <lraider@lraider.eu> - 0.3.1-1
- Repositories where restic can't lock (kio-fuse on smb://, no chmod) are mounted without a lock, with a notification, instead of hanging in "Mounting"

* Wed Nov 25 2026 lraider <lraider@lraider.eu> - 0.3.0-1
- Network folders (smb://, sftp://, ftp://, webdav://, …) get the menu entries through kio-fuse (recommended); building the menu waits at most 2 seconds for it
- SkipSlowFilesystems also skips network folders, except for Open and Unmount on a mounted repository

* Wed Nov 25 2026 lraider <lraider@lraider.eu> - 0.2.1-1
- Mount points are built on the resolved base folder (symlinked BaseDirectory hung)
- A second daemon instance no longer unmounts the running one's mounts
- Startup cleanup only touches mounts from the old state file
- A cancelled mount is never reported as mounted
- Cancel and logout stop a mounting restic with SIGINT (no stale lock)
- TimeoutMinutes is limited to one week (overflow)
- The idle warning closes when the mount is used again
- The busy-unmount dialog lists programs on separate lines
- The settings dialog title shows the version
- The tray menu no longer has the one-shot "Keep Mounted" item

* Wed Nov 25 2026 lraider <lraider@lraider.eu> - 0.2.0-1
- Idle unmount: a file manager showing the mount (inotify watch) counts as use
- Idle unmount: checks are scheduled at the warning/unmount deadlines
- Settings changed before a mount apply to its idle timing
- Settings dialog opens big enough, without a Help button

* Wed Nov 25 2026 lraider <lraider@lraider.eu> - 0.1.0-1
- First package
