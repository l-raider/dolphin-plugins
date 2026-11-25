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

%description
Adds "Mount restic repository", "Open mounted repository" and "Unmount
restic repository" to Dolphin's context menu for local restic repositories.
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

%check
# Unit tests only: the integration tests need FUSE and restic, the plugin's
# Wayland/X11 runs need KWin and Xvfb.
%ctest -- -L unit -LE "wayland|x11"

%files
%license LICENSE
%doc resticmount/README.md
%{_kf6_qtplugindir}/kf6/kfileitemaction/resticmountaction.so
%{_libexecdir}/dolphin-restic-mountd
%{_datadir}/dbus-1/services/org.kde.DolphinResticMount.service
%{_kf6_datadir}/knotifications6/dolphin-restic-mount.notifyrc
%{_kf6_datadir}/config.kcfg/resticmountsettings.kcfg

%changelog
* Wed Nov 25 2026 lraider <lraider@lraider.eu> - 0.2.0-1
- Idle unmount: a file manager showing the mount (inotify watch) counts as use
- Idle unmount: checks are scheduled at the warning/unmount deadlines
- Settings changed before a mount apply to its idle timing
- Settings dialog opens big enough, without a Help button

* Wed Nov 25 2026 lraider <lraider@lraider.eu> - 0.1.0-1
- First package
