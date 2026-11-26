# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Example: install dolphin-restic-mount on NixOS from a pinned commit of
# https://github.com/l-raider/dolphin-plugins. Copy this file next to
# /etc/nixos/configuration.nix and add it to its imports:
#
#   imports = [ ./hardware-configuration.nix ./dolphin-restic-mount.nix ];
#
# then run `sudo nixos-rebuild switch`. Nothing else is needed: Dolphin finds
# the plugin and D-Bus the helper through the system profile; settings are
# per user in ~/.config/dolphin-resticmountrc.
#
# To update: put another commit in `rev` and its hash in `sha256`, from
#   nix-prefetch-url --unpack https://github.com/l-raider/dolphin-plugins/archive/<rev>.tar.gz
{ pkgs, ... }:

let
  rev = "4726ac91eed9cccbdccce1a22693ccfdfa0f01f3"; # version 0.4.0
  dolphin-plugins = builtins.fetchTarball {
    url = "https://github.com/l-raider/dolphin-plugins/archive/${rev}.tar.gz";
    sha256 = "05j9ilnklfy0jk242pvz387l7dnw5sp6lp6x6abhbbx2r36jdj3f";
  };
in
{
  # Adds pkgs.kdePackages.dolphin-restic-mount.
  nixpkgs.overlays = [ (import "${dolphin-plugins}/nix/overlay.nix") ];

  environment.systemPackages = [ pkgs.kdePackages.dolphin-restic-mount ];
}
