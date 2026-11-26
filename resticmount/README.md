# resticmount

Mount restic repositories from Dolphin's context menu.

Right-click a folder that is a [restic](https://restic.net) repository, local
or on a network location (`smb://`, `sftp://`, …):

| Folder | Menu entries |
|---|---|
| A repository, not mounted | **Mount restic repository** |
| A repository that is mounted | **Open mounted repository**, **Unmount restic repository** |
| A mount point, or anything inside it | **Unmount restic repository** |
| Anything else | nothing |

KDE Plasma 6 only. Repositories are used as folders: local folders, folders
on network or FUSE filesystems, and network locations opened in Dolphin
(through kio-fuse, see below). restic's own remote backends (`sftp:`, `s3:`,
`rest:`, …) are not supported.

## Screenshots

| | |
|---|---|
| <img src="screenshots/mount-menu.png" width="400" alt="Mount restic repository in Dolphin's context menu"> | <img src="screenshots/password.png" width="400" alt="Password dialog with Remember password"> |
| **Mount restic repository** on a repository folder | The password, optionally remembered in KWallet |
| <img src="screenshots/unmount-menu.png" width="400" alt="Unmount restic repository inside the mounted repository"> | <img src="screenshots/tray.png" width="400" alt="Tray menu with the mounted repositories"> |
| The mounted repository; **Unmount restic repository** | The tray icon while repositories are mounted |
| <img src="screenshots/settings.png" width="400" alt="Settings dialog, Idle Unmount page"> | |
| The settings dialog | |

## How it works

The menu entries call **dolphin-restic-mountd**, a small helper started on
demand over D-Bus (`org.kde.DolphinResticMount`). It runs `restic mount`,
asks for the password, shows a tray icon while anything is mounted, unmounts
unused repositories after a while, and quits when nothing is mounted.

- **Mount folder:** `$XDG_RUNTIME_DIR/dolphin-restic-mount/<folder>-<hash>/`
  (private to you, cleared at logout). Copies of a repository at different
  paths get different mount points.
- **Passwords:** a password dialog with *Remember password*; remembered
  passwords are kept in KWallet, folder `dolphin-restic-mount`. Repositories
  without a password are detected once and remembered. The password is given
  to restic on its standard input, never on the command line, in the
  environment or in a file.
- **Opening a mount** (after mounting, or *Open mounted repository*) opens a
  new Dolphin window or tab, depending on Dolphin's settings: a context-menu
  plugin can't change the folder of the current view.
- **Tray icon:** open, unmount, *Keep Mounted Until I Unmount* (no idle
  unmount), *Unmount All*, *Settings…*.
- **Idle unmount:** a mount nobody uses (no open files or working
  directories inside it, and no Dolphin or other file manager window showing
  any folder of it) is unmounted after 30 minutes, with a notification a
  minute before that offers *Keep Mounted*. A mounted repository holds a
  restic lock, which blocks `restic prune`/`forget`/`check`; idle unmount
  keeps that short.
- **Busy mounts:** unmounting a mount that programs still use lists them and
  offers *Unmount Anyway*.
- **Locked or read-only repositories:** the error notification offers
  *Mount without Lock* (`restic --no-lock`).
- **New snapshots** made while mounted show up after up to a minute (restic
  reloads the snapshot list at most about once a minute).
- **Logout:** everything is unmounted cleanly (restic removes its lock).
- Mounts you make yourself with `restic mount` are left alone.
- **Network locations** (`smb://`, `sftp://`, `ftp://`, `webdav://`, … in
  Dolphin) need [kio-fuse](https://invent.kde.org/system/kio-fuse), which
  makes them available as local folders below `$XDG_RUNTIME_DIR/kio-fuse-*/`;
  restic reads the repository there. Without kio-fuse the menu entries don't
  appear on network locations. Building the menu waits up to 2 seconds for
  kio-fuse (an unreachable server), and kio-fuse connects to the server on
  its own, separately from Dolphin. Reading a repository this way is slower
  than from a mounted network share.
- **Locations where restic can't lock** (kio-fuse on `smb://`, which can't
  change file permissions; restic would retry its lock for many minutes) are
  detected before mounting: the repository is mounted without a lock
  (`--no-lock`), with a notification. Don't run `restic prune` on it while
  it is mounted.

## Configuration

`~/.config/dolphin-resticmountrc` is the primary interface; the tray menu's
*Settings…* dialog is a convenience over it. Changes, also hand edits, apply
without a restart. Invalid values fall back to their default (with a warning
in the log, see `journalctl --user`).

```ini
[Mount]
# Folder below which repositories are mounted. Empty: $XDG_RUNTIME_DIR/dolphin-restic-mount.
BaseDirectory=
# Open the repository in Dolphin after mounting.
OpenAfterMount=true
# Absolute path of the restic program. Empty: look up "restic" in PATH at each mount.
ResticExecutable=
# Mount every repository without a lock (--no-lock).
NoLock=false

[Idle]
# Unmount after this many minutes without use (0 to 10080, one week). 0: never.
TimeoutMinutes=30
# How often to check whether mounts are in use, in seconds (5 to 3600).
CheckIntervalSeconds=60
# Notify one minute before an idle unmount (with "Keep Mounted").
WarnBeforeUnmount=true

[Tray]
# Show the tray icon while repositories are mounted.
ShowIcon=true

[ContextMenu]
# Don't look for repositories on slow (network and FUSE) filesystems and
# network locations. "Unmount restic repository" always works.
SkipSlowFilesystems=false
```

If restic can't be found or used, mounting shows a dialog explaining the
problem and the config line to fix it, with **Browse…** to pick the program.
restic 0.17.0 or newer is required.

## Building

Part of this repository's CMake build (`-DBUILD_RESTICMOUNT=ON`, the default).
Needs Qt ≥ 6.8, KDE Frameworks ≥ 6.13 (Config, ConfigWidgets, CoreAddons, I18n,
KIO, Notifications, StatusNotifierItem, Wallet, WidgetsAddons, WindowSystem),
and at run time restic and `fusermount3` (kio-fuse for network locations).

```sh
cmake --preset release && cmake --build --preset release
cmake --install build/release --prefix /usr
```

Installed files: the plugin (`kf6/kfileitemaction/resticmountaction.so`), the
daemon (`libexec/dolphin-restic-mountd`), its D-Bus service file, the
notifications file, the settings schema and the translations. Enable the entries in Dolphin
under *Configure Dolphin → Context Menu* ("Mount restic Repositories").

## Translations

`po/<language>/dolphin_resticmount.po`, one per language KDE ships Dolphin in;
the names and descriptions in `data/dolphin-restic-mount.notifyrc` and
`src/plugin/resticmountaction.json` carry their translations inline. To update
after changing strings, extract the template with `Messages.sh` (KDE's
`extractrc`/`xgettext` conventions, as in KDE's scripty) and `msgmerge` each
file against it.

## Tests

```sh
cmake --preset debug && cmake --build --preset debug && ctest --preset debug
```

Every test runs isolated (`cmake/run-isolated.sh`): temporary `HOME` and XDG
directories and a private D-Bus session that can't start installed services.
The plugin tests also run under a headless KWin (Wayland) and Xvfb (X11). The
integration tests use real restic and FUSE against repositories built by
`tools/restic-test-setup.sh` (vendored from kio-restic; `--quick` by default,
`-DRESTICMOUNT_FULL_FIXTURES=ON` for all scenarios) and are skipped without
restic, `fusermount3` or `/dev/fuse`.

Gates:

- `cmake --preset coverage && cmake --build --preset coverage && ctest --preset coverage && cmake --build --preset coverage --target coverage-resticmount`:
  100 % line and function coverage. Excluded, and only these:
  `src/daemon/main.cpp` (wiring) and `src/daemon/kwalletpasswordstore.cpp`
  (a wallet can't be created unattended in a test session).
- `cmake --preset lint && cmake --build --preset lint`: clang-tidy
  (`.clang-tidy`), warnings are errors.
- `cmake --preset asan && cmake --build --preset asan && ctest --preset asan`:
  AddressSanitizer and UndefinedBehaviorSanitizer.

### Manual checklist (KWallet; before each release, in a Plasma session)

- Mount a password repository with *Remember password*: the entry appears in
  KWallet Manager, folder `dolphin-restic-mount`; the next mount asks nothing.
- Mount a repository without a password: the second mount is immediate.
- Change a repository's password: the dialog says the remembered one was not
  accepted; *Remember password* replaces it.
- Disable KWallet: mounting still works, without *Remember password*.
- *Settings… → Passwords → Forget All Remembered Passwords*: the folder is emptied.
