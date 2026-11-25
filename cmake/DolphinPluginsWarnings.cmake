# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later

# dolphin_plugins_warnings(<target>): the warning set every target in this
# repository builds with. Warnings are errors.
function(dolphin_plugins_warnings target)
    target_compile_options(${target} PRIVATE
        -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion
        -Wnon-virtual-dtor -Wold-style-cast -Wcast-align -Wunused
        -Woverloaded-virtual -Wnull-dereference -Wdouble-promotion
        -Wimplicit-fallthrough -Werror
        # Designated initializers may leave out members that have default
        # member initializers; that is the point of them (C++20).
        -Wno-missing-field-initializers)
endfunction()
