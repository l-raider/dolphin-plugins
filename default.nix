# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later
#
# nix-build   -> ./result (plugin, daemon, D-Bus service, translations)
# NixOS: see nix/overlay.nix.
{
  pkgs ? import <nixpkgs> { },
}:
(pkgs.extend (import ./nix/overlay.nix)).kdePackages.dolphin-restic-mount
