# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Vorthas

# Tests of src/Widgets on their own, run offscreen with XDG_CONFIG_HOME in
# the build directory, so the user's settings are never touched.
#
# FavoritesFileDialogTests: the file dialog with favorite folders. Shared
# with pf2monster, like the dialog (see tools/renderingDrift.sh).
foreach(suite FavoritesFileDialogTests)
    add_executable(${suite} ${suite}.cpp)
    target_link_libraries(${suite} PRIVATE pf2scribe_core Qt6::Test)
    add_test(NAME ${suite} COMMAND ${suite})
    set_tests_properties(${suite} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/config-${suite}"
        TIMEOUT 120)
endforeach()
