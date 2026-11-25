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
