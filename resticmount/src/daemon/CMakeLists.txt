# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later

# Everything but main(), so tests can link it.
add_library(resticmount_daemon STATIC
    configfilewatcher.cpp
    daemontypes.cpp
    dbusservice.cpp
    knotifier.cpp
    kwalletpasswordstore.cpp
    lifetime.cpp
    messages.cpp
    mountmanager.cpp
    procmounttable.cpp
    resticprocess.cpp
    services.h
    settingsdialog.cpp
    systemservices.cpp
    traycontroller.cpp
    traymenumodel.cpp
    unixsignals.cpp
    widgetmountui.cpp
    windowparent.cpp)
ki18n_wrap_ui(resticmount_daemon
    contextmenupage.ui
    idlepage.ui
    mountingpage.ui
    passwordspage.ui
    traypage.ui)
target_include_directories(resticmount_daemon PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(resticmount_daemon
    PUBLIC
        resticmount_core
        resticmount_settings
        Qt6::DBus
        Qt6::Widgets
        KF6::ConfigWidgets
    PRIVATE
        KF6::I18n
        KF6::KIOGui
        KF6::Notifications
        KF6::StatusNotifierItem
        KF6::Wallet
        KF6::WidgetsAddons
        KF6::WindowSystem)
dolphin_plugins_warnings(resticmount_daemon)
dolphin_plugins_clang_tidy(resticmount_daemon)

add_executable(${RESTICMOUNT_DAEMON_NAME} main.cpp)
target_link_libraries(${RESTICMOUNT_DAEMON_NAME} PRIVATE resticmount_daemon KF6::I18n)
dolphin_plugins_warnings(${RESTICMOUNT_DAEMON_NAME})
dolphin_plugins_clang_tidy(${RESTICMOUNT_DAEMON_NAME})
install(TARGETS ${RESTICMOUNT_DAEMON_NAME} DESTINATION ${KDE_INSTALL_LIBEXECDIR})
