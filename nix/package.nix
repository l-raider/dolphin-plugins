# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later
#
# dolphin-restic-mount for nixpkgs, in the kdePackages scope: see overlay.nix
# (pkgs.kdePackages.dolphin-restic-mount) and ../default.nix (nix-build).
# No NixOS module is needed: the Dolphin plugin and the D-Bus service file are
# found through environment.systemPackages, and the settings are per user in
# ~/.config/dolphin-resticmountrc.
{
  lib,
  stdenv,
  cmake,
  ninja,
  gettext,
  extra-cmake-modules,
  wrapQtAppsHook,
  qtbase,
  kconfig,
  kconfigwidgets,
  kcoreaddons,
  ki18n,
  kio,
  knotifications,
  kstatusnotifieritem,
  kwallet,
  kwidgetsaddons,
  kwindowsystem,
  dbus,
  procps,
  shared-mime-info,
  restic,
}:

let
  # The version is set only in the top-level CMakeLists.txt (as in
  # packaging/version.sh).
  version = lib.head (
    builtins.match ".*project\\(dolphin-plugins VERSION ([0-9]+\\.[0-9]+\\.[0-9]+) .*" (
      builtins.readFile ../CMakeLists.txt
    )
  );
in
stdenv.mkDerivation {
  pname = "dolphin-restic-mount";
  inherit version;

  # Only the files the build reads, so local build trees and restic fixtures
  # (build/) never reach the store.
  src = lib.fileset.toSource {
    root = ./..;
    fileset = lib.fileset.unions [
      ../CMakeLists.txt
      ../LICENSE
      ../cmake
      ../resticmount
    ];
  };

  # The test helpers are run directly (#!/usr/bin/env bash, not in the sandbox).
  postPatch = ''
    patchShebangs cmake resticmount/tests resticmount/tools
  '';

  nativeBuildInputs = [
    cmake
    ninja
    gettext
    extra-cmake-modules
    wrapQtAppsHook
  ];

  buildInputs = [
    qtbase
    kconfig
    kconfigwidgets
    kcoreaddons
    ki18n
    kio
    knotifications
    kstatusnotifieritem
    kwallet
    kwidgetsaddons
    kwindowsystem
  ];

  cmakeFlags = [
    (lib.cmakeBool "BUILD_RESTICMOUNT" true)
    (lib.cmakeBool "DOLPHIN_PLUGINS_WERROR" false)
    (lib.cmakeBool "BUILD_TESTING" true)
  ];

  # The daemon (libexec/dolphin-restic-mountd, started by D-Bus) is wrapped.
  # nixpkgs' restic is a fallback at the end of PATH: a restic from the
  # profile, or ResticExecutable in the config, is used first. fusermount3
  # must stay the setuid wrapper from /run/wrappers/bin, so it is not added.
  qtWrapperArgs = [ "--suffix PATH : ${lib.makeBinPath [ restic ]}" ];

  doCheck = true;
  # run-isolated.sh: private D-Bus session (dbus-run-session), pgrep.
  nativeCheckInputs = [
    dbus
    procps
  ];
  # Unit tests only, as in the rpm and deb: the integration tests need FUSE and
  # restic fixtures, the plugin's Wayland/X11 runs need KWin and Xvfb.
  # The tests that open a folder need the MIME database (inode/directory).
  checkPhase = ''
    runHook preCheck
    export DOLPHIN_PLUGINS_TEST_DATA_DIRS=${shared-mime-info}/share
    ctest --output-on-failure -j $NIX_BUILD_CORES -L unit -LE 'wayland|x11'
    runHook postCheck
  '';

  meta = {
    description = "Mount restic repositories from Dolphin's context menu";
    longDescription = ''
      Adds "Mount restic repository", "Open mounted repository" and "Unmount
      restic repository" to Dolphin's context menu for restic repositories in
      local folders and, through kio-fuse, on network locations. A helper
      started on demand over D-Bus (dolphin-restic-mountd) runs "restic
      mount", asks for the password (optionally remembered in KWallet), shows
      a tray icon while repositories are mounted and unmounts unused ones.
    '';
    license = lib.licenses.gpl3Plus;
    platforms = lib.platforms.linux;
  };
}
