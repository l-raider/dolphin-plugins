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
