# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later

# KConfigXT settings, shared by the plugin, the daemon and the dialog.
add_library(resticmount_settings STATIC loadsettings.cpp)
kconfig_add_kcfg_files(resticmount_settings resticmountsettings.kcfgc)
set_target_properties(resticmount_settings PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(resticmount_settings PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(resticmount_settings PUBLIC resticmount_core KF6::ConfigCore)
dolphin_plugins_warnings(resticmount_settings)
dolphin_plugins_clang_tidy(resticmount_settings)
install(FILES resticmountsettings.kcfg DESTINATION ${KDE_INSTALL_KCFGDIR})
