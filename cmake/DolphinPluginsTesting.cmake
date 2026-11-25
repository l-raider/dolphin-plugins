# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later

include(CTest)

if(BUILD_TESTING)
    find_package(Qt6 ${QT_MIN_VERSION} CONFIG REQUIRED COMPONENTS Test)
    find_program(DBUS_RUN_SESSION_EXECUTABLE dbus-run-session REQUIRED)
endif()

set(DOLPHIN_PLUGINS_RUN_ISOLATED "${CMAKE_CURRENT_LIST_DIR}/run-isolated.sh")
set(DOLPHIN_PLUGINS_RUN_IN_KWIN "${CMAKE_CURRENT_LIST_DIR}/run-in-kwin.sh")
set(DOLPHIN_PLUGINS_RUN_IN_XVFB "${CMAKE_CURRENT_LIST_DIR}/run-in-xvfb.sh")

# dolphin_plugins_add_test(<target> [WAYLAND|X11] [NAME <test name>] [LABELS <label>...] [ARGS <arg>...] [TIMEOUT <s>])
# Registers <target> as a CTest test that always runs in an isolated
# environment (temporary HOME/XDG dirs, private D-Bus session), see
# run-isolated.sh. Tests must never touch the real config, wallet, runtime
# directory or session bus. WAYLAND: run it as a client of a headless KWin
# (run-in-kwin.sh), for Wayland-only code; skipped without kwin_wayland.
# X11: run it on a virtual X server (run-in-xvfb.sh); skipped without xvfb-run.
function(dolphin_plugins_add_test target)
    cmake_parse_arguments(ARG "WAYLAND;X11" "TIMEOUT;NAME" "LABELS;ARGS" ${ARGN})
    set(name ${target})
    if(ARG_NAME)
        set(name ${ARG_NAME})
    endif()
    set(wrapper)
    if(ARG_WAYLAND)
        set(wrapper ${DOLPHIN_PLUGINS_RUN_IN_KWIN})
    elseif(ARG_X11)
        set(wrapper ${DOLPHIN_PLUGINS_RUN_IN_XVFB})
    endif()
    add_test(NAME ${name}
        COMMAND ${DOLPHIN_PLUGINS_RUN_ISOLATED} ${wrapper} $<TARGET_FILE:${target}> ${ARG_ARGS})
    set(target ${name})
    if(ARG_LABELS)
        set_tests_properties(${target} PROPERTIES LABELS "${ARG_LABELS}")
    endif()
    if(ARG_TIMEOUT)
        set_tests_properties(${target} PROPERTIES TIMEOUT ${ARG_TIMEOUT})
    else()
        set_tests_properties(${target} PROPERTIES TIMEOUT 120)
    endif()
    # Exit code 77 means "skipped" (e.g. no /dev/fuse for integration tests).
    set_tests_properties(${target} PROPERTIES SKIP_RETURN_CODE 77)
endfunction()
