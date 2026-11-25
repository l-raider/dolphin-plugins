# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later

# resticmount_add_test(<name> [LIBS <lib>...] [SOURCES <src>...] [LABELS ...] [TIMEOUT s])
# <name>_test.cpp + extra sources, linked to Qt6::Test and LIBS, run isolated.
function(resticmount_add_test name)
    cmake_parse_arguments(ARG "" "TIMEOUT" "LIBS;SOURCES;LABELS" ${ARGN})
    add_executable(${name}_test ${name}_test.cpp ${ARG_SOURCES})
    target_link_libraries(${name}_test PRIVATE Qt6::Test ${ARG_LIBS})
    target_include_directories(${name}_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    dolphin_plugins_warnings(${name}_test)
    set(extra)
    if(ARG_TIMEOUT)
        list(APPEND extra TIMEOUT ${ARG_TIMEOUT})
    endif()
    if(NOT ARG_LABELS)
        set(ARG_LABELS unit)
    endif()
    dolphin_plugins_add_test(${name}_test LABELS ${ARG_LABELS} ${extra})
endfunction()

# Core (no UI).
resticmount_add_test(repocheck LIBS resticmount_core)
resticmount_add_test(lockprobe LIBS resticmount_core)
resticmount_add_test(mountinfo LIBS resticmount_core)
resticmount_add_test(mountpoint LIBS resticmount_core)
resticmount_add_test(statefile LIBS resticmount_core)
resticmount_add_test(procscanner LIBS resticmount_core)
resticmount_add_test(resticcommand LIBS resticmount_core)
resticmount_add_test(resticbinary LIBS resticmount_core)
resticmount_add_test(passwordstore LIBS resticmount_core)
resticmount_add_test(authflow LIBS resticmount_core)
resticmount_add_test(mountregistry LIBS resticmount_core)
resticmount_add_test(idletracker LIBS resticmount_core)
resticmount_add_test(menudecision LIBS resticmount_core)
resticmount_add_test(settings LIBS resticmount_settings)

# Daemon (fake restic and fusermount scripts in data/).
function(resticmount_add_daemon_test name)
    resticmount_add_test(${name} LIBS resticmount_daemon KF6::I18n ${ARGN})
    target_compile_definitions(${name}_test PRIVATE
        FAKE_RESTIC="${CMAKE_CURRENT_SOURCE_DIR}/data/fake-restic.sh"
        FAKE_FUSERMOUNT="${CMAKE_CURRENT_SOURCE_DIR}/data/fake-fusermount.sh"
        NOTIFYRC="${CMAKE_CURRENT_SOURCE_DIR}/../data/dolphin-restic-mount.notifyrc")
endfunction()
resticmount_add_daemon_test(mountmanager)
resticmount_add_daemon_test(daemonparts)
resticmount_add_daemon_test(widgetmountui LIBS KF6::WidgetsAddons)
resticmount_add_daemon_test(tray LIBS KF6::StatusNotifierItem)
resticmount_add_daemon_test(settingsdialog LIBS KF6::ConfigWidgets)
# The version as CMake knows it, to check the generated version.h.
target_compile_definitions(settingsdialog_test PRIVATE PROJECT_VERSION_FOR_TEST="${PROJECT_VERSION}")
resticmount_add_daemon_test(knotifier)
resticmount_add_daemon_test(dbusservice LIBS KF6::KIOGui)

# Dolphin plugin: offscreen, as a Wayland client of a headless KWin, and on Xvfb.
resticmount_add_test(plugin LIBS resticmount_action KF6::KIOWidgets KF6::CoreAddons KF6::ConfigCore Qt6::DBus Qt6::Widgets)
target_compile_definitions(plugin_test PRIVATE PLUGIN_FILE="$<TARGET_FILE:resticmountaction>")
add_dependencies(plugin_test resticmountaction)
dolphin_plugins_add_test(plugin_test WAYLAND NAME plugin_wayland_test LABELS unit wayland)
dolphin_plugins_add_test(plugin_test X11 NAME plugin_x11_test LABELS unit x11)

# Integration: real restic + FUSE against tools/restic-test-setup.sh fixtures.
# The fixtures are built (or found up to date) by a CTest fixture first.
option(RESTICMOUNT_FULL_FIXTURES "Build every restic test scenario (slow), not just --quick" OFF)
set(RESTICMOUNT_TEST_DIR "${CMAKE_BINARY_DIR}/restic-fixtures" CACHE PATH "Where restic-test-setup.sh builds the test repositories")
set(_setup "${CMAKE_CURRENT_SOURCE_DIR}/../tools/restic-test-setup.sh")
set(_quick --quick)
if(RESTICMOUNT_FULL_FIXTURES)
    set(_quick)
endif()
add_test(NAME restic_fixtures COMMAND ${CMAKE_COMMAND} -E env RESTICMOUNT_TEST_DIR=${RESTICMOUNT_TEST_DIR} ${_setup} ${_quick})
set_tests_properties(restic_fixtures PROPERTIES FIXTURES_SETUP restic_fixtures TIMEOUT 1800 LABELS integration)

resticmount_add_daemon_test(integration LIBS resticmount_action KF6::KIOWidgets TIMEOUT 900 LABELS integration)
target_compile_definitions(integration_test PRIVATE SETUP_SCRIPT="${_setup}")
set_tests_properties(integration_test PROPERTIES
    FIXTURES_REQUIRED restic_fixtures
    ENVIRONMENT "RESTICMOUNT_TEST_DIR=${RESTICMOUNT_TEST_DIR}")

# The real daemon binary with real restic + FUSE, started by D-Bus activation
# (covers main.cpp's wiring).
add_test(NAME daemon_activation_test
    COMMAND ${DOLPHIN_PLUGINS_RUN_ISOLATED} ${CMAKE_CURRENT_SOURCE_DIR}/daemon_activation_test.sh
        $<TARGET_FILE:${RESTICMOUNT_DAEMON_NAME}>)
set_tests_properties(daemon_activation_test PROPERTIES
    TIMEOUT 300
    LABELS integration
    SKIP_RETURN_CODE 77
    FIXTURES_REQUIRED restic_fixtures
    ENVIRONMENT "RESTICMOUNT_TEST_DIR=${RESTICMOUNT_TEST_DIR}")

# Idle unmount end to end on real time (real daemon, restic, FUSE, Dolphin).
add_test(NAME idle_e2e_test
    COMMAND ${DOLPHIN_PLUGINS_RUN_ISOLATED} ${CMAKE_CURRENT_SOURCE_DIR}/idle_e2e_test.sh
        $<TARGET_FILE:${RESTICMOUNT_DAEMON_NAME}>)
set_tests_properties(idle_e2e_test PROPERTIES
    TIMEOUT 600
    LABELS "integration;slow"
    SKIP_RETURN_CODE 77
    FIXTURES_REQUIRED restic_fixtures
    ENVIRONMENT "RESTICMOUNT_TEST_DIR=${RESTICMOUNT_TEST_DIR}")
