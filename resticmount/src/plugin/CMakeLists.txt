# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later

# The action without the factory, so tests can link it.
add_library(resticmount_action STATIC kiofuse.cpp parentwindowrequest.cpp resticmountaction.cpp)
set_target_properties(resticmount_action PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(resticmount_action PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(resticmount_action
    PUBLIC
        resticmount_core
        resticmount_settings
        KF6::KIOWidgets
    PRIVATE
        Qt6::DBus
        KF6::I18n
        KF6::KIOCore
        KF6::KIOGui
        KF6::WindowSystem)
dolphin_plugins_warnings(resticmount_action)
dolphin_plugins_clang_tidy(resticmount_action)

kcoreaddons_add_plugin(resticmountaction
    SOURCES plugin.cpp
    INSTALL_NAMESPACE "kf6/kfileitemaction")
target_link_libraries(resticmountaction PRIVATE resticmount_action)
dolphin_plugins_warnings(resticmountaction)
