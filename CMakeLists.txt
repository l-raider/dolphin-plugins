# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.22)
project(dolphin-plugins VERSION 0.3.0 LANGUAGES CXX)

# API floor: Debian 13 ships KF 6.13 and Qt 6.8. Never use newer APIs without
# a version check.
set(QT_MIN_VERSION 6.8.0)
set(KF_MIN_VERSION 6.13.0)

find_package(ECM ${KF_MIN_VERSION} REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH} ${CMAKE_CURRENT_SOURCE_DIR}/cmake)

include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(ECMDeprecationSettings)
include(FeatureSummary)

# KDECompilerSettings picks an older default; every plugin here is C++23.
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BUILD_RESTICMOUNT "Build the restic mount plugin (resticmount/)" ON)
option(DOLPHIN_PLUGINS_COVERAGE "Instrument for coverage (gcov)" OFF)
option(DOLPHIN_PLUGINS_SANITIZERS "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(DOLPHIN_PLUGINS_CLANG_TIDY "Run clang-tidy while compiling; warnings are errors" OFF)

include(DolphinPluginsWarnings)
include(DolphinPluginsCoverage)
include(DolphinPluginsSanitizers)
include(DolphinPluginsClangTidy)
include(DolphinPluginsTesting)

add_definitions(-DQT_NO_URL_CAST_FROM_STRING -DQT_NO_CAST_FROM_ASCII -DQT_NO_CAST_TO_ASCII)

if(BUILD_RESTICMOUNT)
    add_subdirectory(resticmount)
endif()

feature_summary(WHAT ALL INCLUDE_QUIET_PACKAGES FATAL_ON_MISSING_REQUIRED_PACKAGES)
