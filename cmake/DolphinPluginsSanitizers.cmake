# SPDX-FileCopyrightText: 2026 lraider
# SPDX-License-Identifier: GPL-3.0-or-later

if(DOLPHIN_PLUGINS_SANITIZERS)
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
    # The sanitizer runtime is linked into executables only; a plugin module
    # resolves its symbols from the executable that loads it. KDE's
    # --no-undefined would reject that, so drop it for these builds.
    foreach(var CMAKE_SHARED_LINKER_FLAGS CMAKE_MODULE_LINKER_FLAGS)
        string(REPLACE "-Wl,--no-undefined" "" ${var} "${${var}}")
    endforeach()
endif()
