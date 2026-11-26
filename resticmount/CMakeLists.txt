# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later
#
# resticmount: "Mount restic repository" / "Unmount restic repository" in
# Dolphin's context menu, with a helper daemon that owns the restic mounts.

find_package(Qt6 ${QT_MIN_VERSION} CONFIG REQUIRED COMPONENTS Core DBus Gui Widgets)
find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS
    Config
    ConfigWidgets
    CoreAddons
    I18n
    KIO
    Notifications
    StatusNotifierItem
    Wallet
    WidgetsAddons
    WindowSystem)

find_program(FUSERMOUNT3_EXECUTABLE fusermount3)
set_package_properties(fusermount3 PROPERTIES TYPE RUNTIME PURPOSE "Unmounting busy or dead restic mounts")

# Any API deprecated at the floor versions is a build error.
ecm_set_disabled_deprecation_versions(QT ${QT_MIN_VERSION} KF ${KF_MIN_VERSION})

add_definitions(-DTRANSLATION_DOMAIN=\"dolphin_resticmount\")

# The D-Bus name. org.kde.* is KDE's namespace (chosen deliberately).
set(RESTICMOUNT_DBUS_SERVICE "org.kde.DolphinResticMount")
set(RESTICMOUNT_DBUS_PATH "/org/kde/DolphinResticMount")
set(RESTICMOUNT_DAEMON_NAME "dolphin-restic-mountd")

add_subdirectory(src/core)
add_subdirectory(src/settings)
add_subdirectory(src/daemon)
add_subdirectory(src/plugin)
add_subdirectory(data)

# Translations: po/<language>/dolphin_resticmount.po (template: Messages.sh).
ki18n_install(po)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

# Coverage gate (§8): 100 % lines and functions on our sources. Exclusions,
# in this one place:
# - daemon/main.cpp: process entry point, only wiring.
# - daemon/kwalletpasswordstore.cpp: KWallet can't be used unattended in an
#   isolated test session (verified 2026-11-25); covered by the manual
#   checklist instead.
dolphin_plugins_add_coverage_gate(NAME coverage-resticmount
    FILTER "${CMAKE_CURRENT_SOURCE_DIR}/src/"
    EXCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/src/daemon/main\\.cpp"
    EXCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/src/daemon/kwalletpasswordstore\\.(cpp|h)")
