# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Adds pkgs.kdePackages.dolphin-restic-mount. NixOS configuration.nix:
#
#   nixpkgs.overlays = [ (import /path/to/dolphin-plugins/nix/overlay.nix) ];
#   environment.systemPackages = [ pkgs.kdePackages.dolphin-restic-mount ];
final: prev: {
  kdePackages = prev.kdePackages.overrideScope (
    kfinal: kprev: {
      dolphin-restic-mount = kfinal.callPackage ./package.nix { };
    }
  );
}
