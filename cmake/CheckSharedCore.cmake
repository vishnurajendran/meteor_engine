# ---------------------------------------------------------------------------
# CheckSharedCore.cmake  (script mode: cmake -DCONFIG=<file> -P CheckSharedCore.cmake)
# ---------------------------------------------------------------------------
# meteor_core (CMakeLists.txt) compiles the core sources that are the same for
# the editor and the player once, and links them into both. Which core .cpp
# files qualify is decided at configure time: a file that tests METEOR_EDITOR,
# METEOR_PLAYER, EDITOR_APPLICATION or PLAYER_APPLICATION is compiled into each
# executable instead.
#
# A shared file that starts testing those defines after configure would be
# compiled once without them - silently wrong in the editor. This check runs
# whenever a shared file changes and stops the build until CMake is re-run.
#
# CONFIG is written by CMakeLists.txt and sets:
#   METEOR_TARGET_DEFINES_REGEX  the defines to look for
#   METEOR_SHARED_CORE_FILES     the shared .cpp files
#   METEOR_SHARED_CORE_STAMP     file to touch when the check passes
# ---------------------------------------------------------------------------

include("${CONFIG}")

set(_offenders)
foreach (_file IN LISTS METEOR_SHARED_CORE_FILES)
    if (NOT EXISTS "${_file}")
        continue()   # deleted - CMake re-runs its globs and drops it
    endif()
    file(STRINGS "${_file}" _hits REGEX "${METEOR_TARGET_DEFINES_REGEX}" LIMIT_COUNT 1)
    if (_hits)
        list(APPEND _offenders "${_file}")
    endif()
endforeach()

if (_offenders)
    list(JOIN _offenders "\n  " _list)
    message(FATAL_ERROR
            "These core files now use the editor/player defines "
            "(${METEOR_TARGET_DEFINES_REGEX}), but they are compiled once and shared "
            "by both executables:\n  ${_list}\n"
            "Re-run CMake (in CLion: File > Reload CMake Project) so they are compiled "
            "per executable, then build again.")
endif()

file(TOUCH "${METEOR_SHARED_CORE_STAMP}")
