# dolphin-plugins

Plugins for the Dolphin file manager (KDE Plasma 6). One subfolder per plugin;
each can be switched off at configure time.

| Plugin | Option | What it does |
|---|---|---|
| [resticmount](resticmount/README.md) | `BUILD_RESTICMOUNT` | Mount and unmount restic repositories from the context menu |

## Building

Needs CMake ≥ 3.25, extra-cmake-modules, Qt ≥ 6.8 and KDE Frameworks ≥ 6.13;
see each plugin's README for the components it uses.

```sh
cmake --preset release
cmake --build --preset release
cmake --install build/release --prefix /usr
```

## Development

Presets (`CMakePresets.json`): `debug`, `release`, `coverage` (GCC + gcovr,
100 % gate per plugin), `lint` (clang-tidy, warnings are errors), `asan`
(AddressSanitizer + UndefinedBehaviorSanitizer). Shared CMake helpers live in
`cmake/`; tests always run isolated (`cmake/run-isolated.sh`). Code follows the
C++ Core Guidelines (C++23), formatted with `.clang-format` (KDE style).

`./cleanup-build.sh` removes everything the builds generate (`build/` and the
`nix-build` link `result`), like `cargo clean`; `--keep-fixtures` keeps the
slow-to-create restic test repositories, `--dry-run` only lists.

## Packages

`packaging/` builds `dolphin-restic-mount` packages into `build/packages/`:

- `packaging/build-rpm.sh` — Fedora RPM, built on the host with `rpmbuild`
  (build dependencies: `sudo dnf builddep build/packages/rpm/SPECS/dolphin-restic-mount.spec`).
- `packaging/build-deb.sh` — Debian 13 package, built in a clean `debian:13`
  podman container (Debian 13 has the minimum KF 6.13 / Qt 6.8, so this also
  checks the version floor).

Both run the unit tests during the build, take the tree from `git archive`
(`--dirty` for uncommitted tracked changes) and accept `--test`: install the
package in a fresh container and mount a real restic repository through the
installed daemon (`packaging/smoke-test.sh`; needs podman and `/dev/fuse`).

## NixOS

`nix/package.nix` packages the plugins as `pkgs.kdePackages.dolphin-restic-mount`
(tested on NixOS 26.05). [`nix/example.nix`](nix/example.nix) installs it
from a pinned commit of this repository: copy it next to
`/etc/nixos/configuration.nix`, add it to `imports` and run
`nixos-rebuild switch`. From a local checkout instead:

```nix
nixpkgs.overlays = [ (import /path/to/dolphin-plugins/nix/overlay.nix) ];
environment.systemPackages = [ pkgs.kdePackages.dolphin-restic-mount ];
```

No NixOS module is needed: Dolphin finds the plugin, and D-Bus the helper,
through the system profile, and the settings are per user in
`~/.config/dolphin-resticmountrc`. The helper uses the first `restic` in PATH
(or `ResticExecutable`), with nixpkgs' restic as a fallback. Network locations
need kio-fuse (installed by Plasma 6). `nix-build` in the repository builds the
package into `./result` and runs the unit tests.
