# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later

# Plain D-Bus activation (no systemd unit, decided): the bus starts the daemon
# on the first Mount call.
set(RESTICMOUNT_DAEMON_PATH "${KDE_INSTALL_FULL_LIBEXECDIR}/${RESTICMOUNT_DAEMON_NAME}")
configure_file(org.kde.DolphinResticMount.service.in ${CMAKE_CURRENT_BINARY_DIR}/${RESTICMOUNT_DBUS_SERVICE}.service @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${RESTICMOUNT_DBUS_SERVICE}.service DESTINATION ${KDE_INSTALL_DBUSSERVICEDIR})

install(FILES dolphin-restic-mount.notifyrc DESTINATION ${KDE_INSTALL_KNOTIFYRCDIR})
