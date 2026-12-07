# ---------------------------------------------------------------------------
# CopyRuntimeDlls.cmake  (script mode, run after linking an executable)
# ---------------------------------------------------------------------------
# Copies every DLL the executable needs into its folder, so the folder runs on
# a machine without MSYS2. Nothing is listed by hand: the executable's imports
# are read (objdump) and followed recursively, so a new dependency is picked
# up on its own.
#
#   -DEXE=<path>           the executable
#   -DPROJECT_DLLS_FILE=<file>  DLLs built by this project
#                               ($<TARGET_RUNTIME_DLLS>), one per line
#   -DSEARCH_DIR=<dir>     where other DLLs come from (the compiler's bin folder)
#   -DOBJDUMP=<path>       objdump, used to read the imports
#
# Windows' own DLLs are skipped: anything resolved in System32/SysWOW64, and
# the api-ms-win-*/ext-ms-* API sets (the Universal CRT, part of Windows 10+).
#
# Also writes <exe name>.dlls next to the executable: the names of the DLLs it
# needs, one per line. The editor's game publisher ships exactly those with
# the player (editor/publishing/game_publisher.cpp).
# ---------------------------------------------------------------------------

get_filename_component(_exe_dir "${EXE}" DIRECTORY)

# 1. DLLs built here (glew, assimp). Usually already in the same folder.
set(_project_dlls)
if (PROJECT_DLLS_FILE AND EXISTS "${PROJECT_DLLS_FILE}")
    file(STRINGS "${PROJECT_DLLS_FILE}" _project_dlls)
endif()
foreach (_dll IN LISTS _project_dlls)
    if (_dll)
        get_filename_component(_name "${_dll}" NAME)
        file(COPY_FILE "${_dll}" "${_exe_dir}/${_name}" ONLY_IF_DIFFERENT)
    endif()
endforeach()

# 2. Everything else the executable (and those DLLs) import.
if (NOT OBJDUMP OR NOT EXISTS "${OBJDUMP}")
    message(WARNING "objdump not found - can't work out which DLLs ${EXE} needs. "
                    "It may only run where its DLLs are on PATH.")
    return()
endif()

set(CMAKE_GET_RUNTIME_DEPENDENCIES_PLATFORM "windows+pe")
set(CMAKE_GET_RUNTIME_DEPENDENCIES_TOOL     "objdump")
set(CMAKE_GET_RUNTIME_DEPENDENCIES_COMMAND  "${OBJDUMP}")

# The executable's own folder first, then the compiler's: a DLL that's already
# shipped is used as is, and the MinGW runtime comes from the toolchain that
# built the executable, not from whatever else is on PATH.
file(GET_RUNTIME_DEPENDENCIES
        EXECUTABLES "${EXE}"
        RESOLVED_DEPENDENCIES_VAR   _resolved
        UNRESOLVED_DEPENDENCIES_VAR _unresolved
        DIRECTORIES "${_exe_dir}" "${SEARCH_DIR}"
        PRE_EXCLUDE_REGEXES  "^[Aa][Pp][Ii]-[Mm][Ss]-.*" "^[Ee][Xx][Tt]-[Mm][Ss]-.*"
        POST_EXCLUDE_REGEXES ".*[/\\\\][Ss][Yy][Ss][Tt][Ee][Mm]32[/\\\\].*"
                             ".*[/\\\\][Ss][Yy][Ss][Ww][Oo][Ww]64[/\\\\].*"
)

set(_copied)
set(_needed)
foreach (_dll IN LISTS _project_dlls)
    if (_dll)
        get_filename_component(_name "${_dll}" NAME)
        list(APPEND _needed "${_name}")
    endif()
endforeach()
foreach (_dll IN LISTS _resolved)
    get_filename_component(_dir  "${_dll}" DIRECTORY)
    get_filename_component(_name "${_dll}" NAME)
    list(APPEND _needed "${_name}")
    file(REAL_PATH "${_dir}" _dir)
    file(REAL_PATH "${_exe_dir}" _real_exe_dir)
    if (_dir STREQUAL _real_exe_dir)
        continue()   # already next to the executable
    endif()
    file(COPY_FILE "${_dll}" "${_exe_dir}/${_name}" ONLY_IF_DIFFERENT)
    list(APPEND _copied "${_name}")
endforeach()

# The list for the publisher. Only rewritten when it changes.
list(REMOVE_DUPLICATES _needed)
list(SORT _needed CASE INSENSITIVE)
list(JOIN _needed "\n" _needed_text)
get_filename_component(_exe_name "${EXE}" NAME_WE)
set(_list_path "${_exe_dir}/${_exe_name}.dlls")
set(_old_text "")
if (EXISTS "${_list_path}")
    file(READ "${_list_path}" _old_text)
endif()
if (NOT _old_text STREQUAL "${_needed_text}\n")
    file(WRITE "${_list_path}" "${_needed_text}\n")
endif()

if (_copied)
    list(JOIN _copied ", " _list)
    message(STATUS "Copied next to ${EXE}: ${_list}")
endif()

if (_unresolved)
    list(JOIN _unresolved ", " _list)
    message(WARNING "${EXE} needs DLLs that weren't found: ${_list}. "
                    "It won't start on a machine that doesn't have them.")
endif()
