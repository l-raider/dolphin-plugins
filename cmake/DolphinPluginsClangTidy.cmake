# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later

# clang-tidy runs on our own sources only: dolphin_plugins_clang_tidy(<target>)
# enables it per target, so generated moc/uic/kcfg code is not checked
# (it is listed in the compilation database but excluded by the header filter
# and by skipping autogen sources, see .clang-tidy).
if(DOLPHIN_PLUGINS_CLANG_TIDY)
    find_program(CLANG_TIDY_EXECUTABLE clang-tidy REQUIRED)
endif()

function(dolphin_plugins_clang_tidy target)
    if(NOT DOLPHIN_PLUGINS_CLANG_TIDY)
        return()
    endif()
    set_target_properties(${target} PROPERTIES
        CXX_CLANG_TIDY "${CLANG_TIDY_EXECUTABLE};--warnings-as-errors=*;--quiet")
    # Generated code (kconfig_compiler, uic, qdbusxml2cpp) isn't ours: call
    # this after adding generated sources so they are skipped. moc output is
    # compiled through AUTOGEN's own translation unit, which CMake doesn't lint.
    get_target_property(sources ${target} SOURCES)
    foreach(src IN LISTS sources)
        get_source_file_property(generated ${src} GENERATED)
        if(generated)
            set_source_files_properties(${src} PROPERTIES SKIP_LINTING ON)
        endif()
    endforeach()
endfunction()
