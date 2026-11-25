# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later

# Warnings are errors in development builds. Distribution packages turn this
# off: their compilers and flags may add new warnings.
option(DOLPHIN_PLUGINS_WERROR "Treat compiler warnings as errors" ON)

# dolphin_plugins_warnings(<target>): the warning set every target in this
# repository builds with.
function(dolphin_plugins_warnings target)
    if(DOLPHIN_PLUGINS_WERROR)
        target_compile_options(${target} PRIVATE -Werror)
    endif()
    target_compile_options(${target} PRIVATE
        -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion
        -Wnon-virtual-dtor -Wold-style-cast -Wcast-align -Wunused
        -Woverloaded-virtual -Wnull-dereference -Wdouble-promotion
        -Wimplicit-fallthrough
        # Designated initializers may leave out members that have default
        # member initializers; that is the point of them (C++20).
        -Wno-missing-field-initializers)
endfunction()
