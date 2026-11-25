# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later

# Coverage instrumentation (gcov). The gate itself lives in the `coverage`
# target each plugin adds with dolphin_plugins_add_coverage_gate().
if(DOLPHIN_PLUGINS_COVERAGE)
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        message(FATAL_ERROR "DOLPHIN_PLUGINS_COVERAGE needs GCC (gcov + gcovr)")
    endif()
    add_compile_options(--coverage -O0 -fno-inline -fno-elide-constructors)
    add_link_options(--coverage)
    find_program(GCOVR_EXECUTABLE gcovr REQUIRED)
endif()

# dolphin_plugins_add_coverage_gate(NAME <target> FILTER <regex>... EXCLUDE <regex>...)
# Adds a target that runs gcovr over the build tree and fails below 100 %
# line and function coverage. FILTER/EXCLUDE are gcovr regexes matched
# against absolute source paths. Run the tests first (ctest), then build the
# target. --merge-lines: a line counts as run when any of its variants ran
# (template instances, or the never-callable deleting destructor of an
# abstract class).
function(dolphin_plugins_add_coverage_gate)
    if(NOT DOLPHIN_PLUGINS_COVERAGE)
        return()
    endif()
    cmake_parse_arguments(ARG "" "NAME" "FILTER;EXCLUDE" ${ARGN})
    set(args --root ${CMAKE_SOURCE_DIR} --object-directory ${CMAKE_BINARY_DIR}
        --fail-under-line 100 --fail-under-function 100
        --merge-lines --exclude-unreachable-branches --exclude-throw-branches
        --txt-metric line --print-summary
        --html-details ${CMAKE_BINARY_DIR}/coverage-${ARG_NAME}/index.html)
    foreach(f IN LISTS ARG_FILTER)
        list(APPEND args --filter ${f})
    endforeach()
    foreach(e IN LISTS ARG_EXCLUDE)
        list(APPEND args --exclude ${e})
    endforeach()
    add_custom_target(${ARG_NAME}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/coverage-${ARG_NAME}
        COMMAND ${GCOVR_EXECUTABLE} ${args}
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
        COMMENT "Coverage gate ${ARG_NAME} (100 % lines and functions)"
        VERBATIM)
endfunction()
