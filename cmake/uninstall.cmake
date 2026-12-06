# SPDX-FileCopyrightText: 2026 orlfman
# SPDX-License-Identifier: GPL-3.0-or-later

# Removes what `cmake --install` recorded in install_manifest.txt.
# Run with: cmake --build <build> --target uninstall
if(NOT EXISTS "${MANIFEST}")
    message(FATAL_ERROR "Nothing to uninstall: ${MANIFEST} not found. Install from this build folder first.")
endif()
file(STRINGS "${MANIFEST}" files)
set(dirs "")
foreach(file IN LISTS files)
    if(IS_SYMLINK "$ENV{DESTDIR}${file}" OR EXISTS "$ENV{DESTDIR}${file}")
        message(STATUS "Removing $ENV{DESTDIR}${file}")
        file(REMOVE "$ENV{DESTDIR}${file}")
    else()
        message(STATUS "Already gone: $ENV{DESTDIR}${file}")
    endif()
    get_filename_component(dir "${file}" DIRECTORY)
    get_filename_component(name "${dir}" NAME)
    if(name STREQUAL "platinum-task-manager")
        list(APPEND dirs "${dir}")
    endif()
endforeach()
# Only this app's own folders, and only when empty.
list(REMOVE_DUPLICATES dirs)
foreach(dir IN LISTS dirs)
    file(GLOB left "$ENV{DESTDIR}${dir}/*")
    if(IS_DIRECTORY "$ENV{DESTDIR}${dir}" AND NOT left)
        file(REMOVE_RECURSE "$ENV{DESTDIR}${dir}") # checked empty above
        message(STATUS "Removing empty $ENV{DESTDIR}${dir}")
    endif()
endforeach()
