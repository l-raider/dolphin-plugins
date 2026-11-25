# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later

# Logic without UI, shared by the daemon and the Dolphin plugin.
add_library(resticmount_core STATIC
    authflow.cpp
    idletracker.cpp
    lockprobe.cpp
    menudecision.cpp
    mountinfo.cpp
    mountpoint.cpp
    mountregistry.cpp
    passwordstore.cpp
    procscanner.cpp
    repocheck.cpp
    resticbinary.cpp
    resticcommand.cpp
    settings.cpp
    statefile.cpp
    windowplatform.cpp)
set_target_properties(resticmount_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
# version.h: the project version, for the settings dialog and the daemon.
configure_file(version.h.in ${CMAKE_CURRENT_BINARY_DIR}/version.h @ONLY)
target_include_directories(resticmount_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(resticmount_core PUBLIC Qt6::Core)
dolphin_plugins_warnings(resticmount_core)
dolphin_plugins_clang_tidy(resticmount_core)
