cmake_minimum_required(VERSION 3.26)

project(meteor_engine VERSION 0.1.0)

# The engine version, in code as METEOR_ENGINE_VERSION (core/engine_version.h).
# Bump it here.
add_compile_definitions(METEOR_ENGINE_VERSION="${PROJECT_VERSION}")
set(CMAKE_CXX_STANDARD 20)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin)

include_directories(${CMAKE_SOURCE_DIR}/src)

option(BUILD_EDITOR "Build editor" ON)
option(BUILD_PLAYER "Build player" ON)

set(PLAYER_NAME MeteorPlayer)
set(EDITOR_NAME Meteorite)

include(FetchContent)

# ---------------------------------------------------------------------------
# SFML
# ---------------------------------------------------------------------------
set(SFML_VERSION 3.0.2)
set(IMGUI_VERSION 1.91.9-docking)
set(IMGUI_SFML_VERSION 3.0)

# It's nice to get stripped-down release zips instead of cloning
# a repo and checking out a tag
FetchContent_Declare(
        SFML
        URL "https://github.com/SFML/SFML/archive/${SFML_VERSION}.zip"
)

# ---------------------------------------------------------------------------
# IMGUI
# ---------------------------------------------------------------------------
FetchContent_Declare(
        imgui
        URL "https://github.com/ocornut/imgui/archive/v${IMGUI_VERSION}.zip"
)

# ---------------------------------------------------------------------------
# IMGUI-SFML
# ---------------------------------------------------------------------------
FetchContent_Declare(
        imgui-sfml
        URL "https://github.com/SFML/imgui-sfml/archive/v${IMGUI_SFML_VERSION}.zip"
)

## Build

# SFML
option(SFML_BUILD_AUDIO "Build audio" OFF)
option(SFML_BUILD_NETWORK "Build network" OFF)
FetchContent_MakeAvailable(sfml)

# Dear ImGui
FetchContent_MakeAvailable(imgui)

# ImGui-SFML
set(IMGUI_DIR ${imgui_SOURCE_DIR})
option(IMGUI_SFML_FIND_SFML "Use find_package to find SFML" OFF)
option(IMGUI_SFML_IMGUI_DEMO "Build imgui_demo.cpp" ON)
FetchContent_MakeAvailable(imgui-sfml)

# ---------------------------------------------------------------------------
# SERIALIZED-CLASS
# ---------------------------------------------------------------------------
FetchContent_Declare(
        serialized_class
        GIT_REPOSITORY  https://github.com/vishnurajendran/serialized_class.git
        GIT_TAG  master
)
FetchContent_MakeAvailable(serialized_class)

# ---------------------------------------------------------------------------
# SPDLOG
# ---------------------------------------------------------------------------
FetchContent_Declare(
        spdlog
        GIT_REPOSITORY https://github.com/gabime/spdlog.git
        GIT_TAG v1.12.0
        GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(spdlog)

# ---------------------------------------------------------------------------
# GLM
# ---------------------------------------------------------------------------
FetchContent_Declare(
        glm
        GIT_REPOSITORY https://github.com/g-truc/glm.git
        GIT_TAG master
        GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(glm)

# ---------------------------------------------------------------------------
# STB
# ---------------------------------------------------------------------------
FetchContent_Declare(
        stb
        GIT_REPOSITORY https://github.com/nothings/stb.git
        # Pinned: stb has no release tags, and a shallow clone of master
        # breaks the update step (rebase with no shared history) whenever
        # upstream moves. Bump the hash deliberately to update.
        GIT_TAG 965c80bc0b138ccf03bfa4a76d7c0a4c8816414a
)
FetchContent_MakeAvailable(stb)

# ---------------------------------------------------------------------------
# IMGUI-File Dialog  (aiekick/ImGuiFileDialog)
# ---------------------------------------------------------------------------
# The library has its own CMakeLists.txt that produces the ImGuiFileDialog
# target, but its find_package(imgui) check fails in a FetchContent setup.
# We point it at our already-fetched imgui source before MakeAvailable so
# the include path resolves correctly.
set(IMGUI_INCLUDE_DIR ${imgui_SOURCE_DIR} CACHE PATH "" FORCE)

FetchContent_Declare(
        imgui-file-dialog
        GIT_REPOSITORY "https://github.com/aiekick/ImGuiFileDialog.git"
        GIT_TAG master
        GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(imgui-file-dialog)

# Ensure imgui headers are visible even if the library's find_package missed them.
target_include_directories(ImGuiFileDialog PUBLIC ${imgui_SOURCE_DIR})

add_library(stb INTERFACE)
target_include_directories(stb INTERFACE ${stb_SOURCE_DIR})

# ---------------------------------------------------------------------------
# diff-match-patch  (leutloff/diff-match-patch-cpp-stl, Apache-2.0)
# ---------------------------------------------------------------------------
# Header-only STL port of Google's diff-match-patch, used by the editor's undo
# history to store entity edits as patches. SOURCE_SUBDIR points at a folder
# that doesn't exist so FetchContent only downloads it: the repo's own
# CMakeLists builds its test programs, which we don't want.
FetchContent_Declare(
        diff_match_patch
        GIT_REPOSITORY https://github.com/leutloff/diff-match-patch-cpp-stl.git
        GIT_TAG master
        SOURCE_SUBDIR do-not-build
)
FetchContent_MakeAvailable(diff_match_patch)

add_library(diff_match_patch INTERFACE)
target_include_directories(diff_match_patch INTERFACE ${diff_match_patch_SOURCE_DIR})

# ---------------------------------------------------------------------------
# IMGUIZMO
# ---------------------------------------------------------------------------
FetchContent_Declare(
        imguizmo
        GIT_REPOSITORY https://github.com/CedricGuillemet/ImGuizmo.git
        GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(imguizmo)

# ImGuizmo now ships its own CMakeLists.txt that creates the target automatically.
# We just patch the existing target with the extra includes/links we need.
target_include_directories(imguizmo PUBLIC
        ${imguizmo_SOURCE_DIR}
        ${imgui_SOURCE_DIR}
)
target_link_libraries(imguizmo PRIVATE ImGui-SFML::ImGui-SFML)

# ---------------------------------------------------------------------------
# IMNODES (editor only - Window/References, the asset reference graph)
# ---------------------------------------------------------------------------
# Its own CMakeLists finds imgui through find_package, which fails in a
# FetchContent build, so only download it (SOURCE_SUBDIR points nowhere) and
# build its single source file against our imgui here.
FetchContent_Declare(
        imnodes
        GIT_REPOSITORY https://github.com/Nelarius/imnodes.git
        GIT_TAG master
        GIT_SHALLOW TRUE
        SOURCE_SUBDIR do-not-build
)
FetchContent_MakeAvailable(imnodes)

add_library(imnodes STATIC ${imnodes_SOURCE_DIR}/imnodes.cpp)
target_include_directories(imnodes PUBLIC
        ${imnodes_SOURCE_DIR}
        ${imgui_SOURCE_DIR}
)
target_link_libraries(imnodes PRIVATE ImGui-SFML::ImGui-SFML)

# ---------------------------------------------------------------------------
# PUGIXML
# ---------------------------------------------------------------------------
FetchContent_Declare(
        pugixml
        GIT_REPOSITORY https://github.com/zeux/pugixml.git
        GIT_TAG v1.15
        GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(pugixml)

# ---------------------------------------------------------------------------
# Vendor Dependencies (GLEW + ASSIMP...)
# ---------------------------------------------------------------------------

# BUILD_SHARED_LIBS is a global switch, so it is turned on only for these two
# fetches and restored afterwards - otherwise Jolt, Lua etc. would flip too.
set(_METEOR_SAVED_BUILD_SHARED_LIBS ${BUILD_SHARED_LIBS})
set(BUILD_SHARED_LIBS ON)

# ---- GLEW (official release tarball) ---------------------------------------
# The GLEW git repo cannot be built directly - its sources are generated at
# release time - so we use the release tarball, which ships a CMake project
# under build/cmake.
set(GLEW_VERSION 2.2.0)
set(BUILD_UTILS OFF CACHE BOOL "" FORCE) # skip glewinfo / visualinfo

# GLEW's CMakeLists asks for cmake_minimum_required(2.8.12), Ignored by CMake 3.x.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

FetchContent_Declare(
        glew
        URL "https://github.com/nigels-com/glew/releases/download/glew-${GLEW_VERSION}/glew-${GLEW_VERSION}.tgz"
        URL_HASH SHA256=d4fc82893cfb00109578d0a1a2337fb8ca335b3ceccf97b97e5cc7f08e4353e1
        SOURCE_SUBDIR build/cmake
)
FetchContent_MakeAvailable(glew)
unset(CMAKE_POLICY_VERSION_MINIMUM)

# GLEW only exports its include dir for installed builds, not in-tree ones.
target_include_directories(glew INTERFACE $<BUILD_INTERFACE:${glew_SOURCE_DIR}/include>)
# GLEW overrides the output dir to its own build folder — put glew32.dll in bin/.
set_target_properties(glew PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_RUNTIME_OUTPUT_DIRECTORY})
# GLEW always defines a static variant too — we don't use it, so don't build it.
set_target_properties(glew_s PROPERTIES EXCLUDE_FROM_ALL TRUE)

# ---- ASSIMP (glTF / GLB, OBJ, FBX) -----------------------------------------
set(ASSIMP_BUILD_TESTS                   OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_ASSIMP_TOOLS            OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_SAMPLES                 OFF CACHE BOOL "" FORCE)
set(ASSIMP_INSTALL                       OFF CACHE BOOL "" FORCE)
set(ASSIMP_NO_EXPORT                     ON  CACHE BOOL "" FORCE) # import only
set(ASSIMP_WARNINGS_AS_ERRORS            OFF CACHE BOOL "" FORCE) # newer GCC warns more
set(ASSIMP_INJECT_DEBUG_POSTFIX          OFF CACHE BOOL "" FORCE) # stops a global "d" postfix leaking out
set(ASSIMP_IGNORE_GIT_HASH               ON  CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_ZLIB                    ON  CACHE BOOL "" FORCE) # bundled zlib — no system dependency

# Disable every importer, then opt in to the formats we support.
# glTF covers both .gltf and .glb; OBJ also reads its .mtl companion.
# To add a format later, add a line here (e.g. ASSIMP_BUILD_COLLADA_IMPORTER)
# and its extension to MStaticMeshAssetImporter::canImport().
set(ASSIMP_BUILD_ALL_IMPORTERS_BY_DEFAULT OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_ALL_EXPORTERS_BY_DEFAULT OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_GLTF_IMPORTER           ON  CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_OBJ_IMPORTER            ON  CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_FBX_IMPORTER            ON  CACHE BOOL "" FORCE)

FetchContent_Declare(
        assimp
        GIT_REPOSITORY https://github.com/assimp/assimp.git
        GIT_TAG v6.0.2
        GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(assimp)

# Restore — everything fetched below this point is static again.
set(BUILD_SHARED_LIBS ${_METEOR_SAVED_BUILD_SHARED_LIBS})
unset(_METEOR_SAVED_BUILD_SHARED_LIBS)

# The force-include below applies to every target defined after it — including
# miniaudio, Jolt and Lua — so they all need to be able to find GL/glew.h.
# Previously the global MSYS2 include path provided that.
include_directories(${glew_SOURCE_DIR}/include)

# ensure glew is first header
# (Engine targets with precompiled headers get it from the PCH instead - see
# meteor_use_pch further down.)
if (MINGW OR WIN32)
    set(METEOR_FORCE_INCLUDE_GLEW ON)
    add_compile_options(-include GL/glew.h)
else()
    set(METEOR_FORCE_INCLUDE_GLEW OFF)
endif()

# ---------------------------------------------------------------------------
# Mini Audio
# ---------------------------------------------------------------------------
FetchContent_Declare(
        miniaudio
        GIT_REPOSITORY https://github.com/mackron/miniaudio.git
        GIT_TAG 0.11.25
        GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(miniaudio)

#----------------------------------------------------------------------------
# Jolt Physics
#----------------------------------------------------------------------------

set(TARGET_UNIT_TESTS       OFF CACHE BOOL "" FORCE)
set(TARGET_HELLO_WORLD      OFF CACHE BOOL "" FORCE)
set(TARGET_PERFORMANCE_TEST OFF CACHE BOOL "" FORCE)
set(TARGET_SAMPLES          OFF CACHE BOOL "" FORCE)
set(TARGET_VIEWER           OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
        JoltPhysics
        GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
        GIT_TAG v5.5.0
        GIT_SHALLOW TRUE
        SOURCE_SUBDIR Build
)

FetchContent_MakeAvailable(JoltPhysics)

#----------------------------------------------------------------------------
# Lua
#----------------------------------------------------------------------------
FetchContent_Declare(
        lua
        URL "https://www.lua.org/ftp/lua-5.4.7.tar.gz"
)
FetchContent_MakeAvailable(lua)

set(LUA_SRC_DIR ${lua_SOURCE_DIR}/src)

add_library(lua_static STATIC
        ${LUA_SRC_DIR}/lapi.c
        ${LUA_SRC_DIR}/lauxlib.c
        ${LUA_SRC_DIR}/lbaselib.c
        ${LUA_SRC_DIR}/lcode.c
        ${LUA_SRC_DIR}/lcorolib.c
        ${LUA_SRC_DIR}/lctype.c
        ${LUA_SRC_DIR}/ldblib.c
        ${LUA_SRC_DIR}/ldebug.c
        ${LUA_SRC_DIR}/ldo.c
        ${LUA_SRC_DIR}/ldump.c
        ${LUA_SRC_DIR}/lfunc.c
        ${LUA_SRC_DIR}/lgc.c
        ${LUA_SRC_DIR}/linit.c
        ${LUA_SRC_DIR}/liolib.c
        ${LUA_SRC_DIR}/llex.c
        ${LUA_SRC_DIR}/lmathlib.c
        ${LUA_SRC_DIR}/lmem.c
        ${LUA_SRC_DIR}/loadlib.c
        ${LUA_SRC_DIR}/lobject.c
        ${LUA_SRC_DIR}/lopcodes.c
        ${LUA_SRC_DIR}/loslib.c
        ${LUA_SRC_DIR}/lparser.c
        ${LUA_SRC_DIR}/lstate.c
        ${LUA_SRC_DIR}/lstring.c
        ${LUA_SRC_DIR}/lstrlib.c
        ${LUA_SRC_DIR}/ltable.c
        ${LUA_SRC_DIR}/ltablib.c
        ${LUA_SRC_DIR}/ltm.c
        ${LUA_SRC_DIR}/lundump.c
        ${LUA_SRC_DIR}/lutf8lib.c
        ${LUA_SRC_DIR}/lvm.c
        ${LUA_SRC_DIR}/lzio.c
)

target_include_directories(lua_static PUBLIC ${LUA_SRC_DIR})

# Lua needs math and dynamic-loading libs on Unix
if(UNIX)
    target_link_libraries(lua_static PRIVATE m dl)
endif()


#----------------------------------------------------------------------------
# Sol2
#----------------------------------------------------------------------------
FetchContent_Declare(
        Sol2
        GIT_REPOSITORY https://github.com/ThePhD/sol2.git
        GIT_TAG        v3.3.0
        GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(sol2)
add_compile_options(-Wno-template-body)

if (MINGW)
    add_compile_options(-Wa,-mbig-obj)
endif()

#----------------------------------------------------------------------------
# RmlUi (screen-space game UI)
#----------------------------------------------------------------------------
# Pinned to a release tag, like SFML. FreeType is SFML's (cmake/FindFreetype.cmake
# makes RmlUi's find_package use it, so there is one copy). The OpenGL 3
# renderer is compiled as an engine source further down, not as an RmlUi
# backend target, as RmlUi's integration guide recommends.
set(RMLUI_VERSION 6.1)

list(PREPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")

set(RMLUI_SAMPLES             OFF        CACHE BOOL   "" FORCE)
set(RMLUI_LUA_BINDINGS        OFF        CACHE BOOL   "" FORCE)   # scripting goes through Meteor's own bindings
set(RMLUI_FONT_ENGINE         "freetype" CACHE STRING "" FORCE)
set(RMLUI_SVG_PLUGIN          OFF        CACHE BOOL   "" FORCE)
set(RMLUI_LOTTIE_PLUGIN       OFF        CACHE BOOL   "" FORCE)
set(RMLUI_PRECOMPILED_HEADERS OFF        CACHE BOOL   "" FORCE)
set(RMLUI_TRACY_PROFILING     OFF        CACHE BOOL   "" FORCE)

FetchContent_Declare(
        rmlui
        URL "https://github.com/mikke89/RmlUi/archive/refs/tags/${RMLUI_VERSION}.zip"
)

# Static, whatever BUILD_SHARED_LIBS says elsewhere (CMP0077: RmlUi's option()
# honours the normal variable).
set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
set(_METEOR_SAVED_BUILD_SHARED_LIBS ${BUILD_SHARED_LIBS})
set(BUILD_SHARED_LIBS OFF)
FetchContent_MakeAvailable(rmlui)
set(BUILD_SHARED_LIBS ${_METEOR_SAVED_BUILD_SHARED_LIBS})
unset(_METEOR_SAVED_BUILD_SHARED_LIBS)

# RmlUi 6 exports namespaced targets; 5.x used RmlCore / RmlDebugger.
if (TARGET RmlUi::Core)
    set(METEOR_RMLUI_CORE     RmlUi::Core)
    set(METEOR_RMLUI_DEBUGGER RmlUi::Debugger)
else()
    set(METEOR_RMLUI_CORE     RmlCore)
    set(METEOR_RMLUI_DEBUGGER RmlDebugger)
endif()

# ---- The OpenGL 3 renderer, adapted ----------------------------------------
# A copy of Backends/RmlUi_Renderer_GL3.cpp with two changes, regenerated on
# configure (and only rewritten when it changes):
#   - GLEW is its GL loader (RMLUI_GL3_CUSTOM_LOADER), not its bundled glad
#   - it composites onto RmlGL3_GetOutputFramebuffer() instead of the default
#     framebuffer, so UI lands in the pipeline's target - the editor's Scene
#     view is a render texture (src/core/engine/ui/rml/rml_gl3_output.h)
set(RMLUI_GL3_SOURCE    "${rmlui_SOURCE_DIR}/Backends/RmlUi_Renderer_GL3.cpp")
set(RMLUI_GL3_GENERATED "${CMAKE_BINARY_DIR}/generated/rmlui/RmlUi_Renderer_GL3.cpp")

file(READ "${RMLUI_GL3_SOURCE}" _METEOR_GL3_TEXT)
string(FIND "${_METEOR_GL3_TEXT}" "glBindFramebuffer(GL_FRAMEBUFFER, 0)" _METEOR_GL3_FOUND)
if (_METEOR_GL3_FOUND EQUAL -1)
    message(WARNING "RmlUi ${RMLUI_VERSION}: the GL3 renderer has no glBindFramebuffer(GL_FRAMEBUFFER, 0) "
                    "to redirect - check how it picks its output framebuffer, or UI may draw to the "
                    "window instead of the editor's Scene view.")
endif()
string(REPLACE "glBindFramebuffer(GL_FRAMEBUFFER, 0)"
               "glBindFramebuffer(GL_FRAMEBUFFER, RmlGL3_GetOutputFramebuffer())"
               _METEOR_GL3_TEXT "${_METEOR_GL3_TEXT}")
string(REPLACE "glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0)"
               "glBindFramebuffer(GL_DRAW_FRAMEBUFFER, RmlGL3_GetOutputFramebuffer())"
               _METEOR_GL3_TEXT "${_METEOR_GL3_TEXT}")
file(WRITE "${RMLUI_GL3_GENERATED}.in"
        "// GENERATED by CMakeLists.txt from RmlUi ${RMLUI_VERSION}'s Backends/RmlUi_Renderer_GL3.cpp. Do not edit.\n"
        "#define RMLUI_GL3_CUSTOM_LOADER <GL/glew.h>\n"
        "#include \"core/engine/ui/rml/rml_gl3_output.h\"\n"
        "${_METEOR_GL3_TEXT}")
configure_file("${RMLUI_GL3_GENERATED}.in" "${RMLUI_GL3_GENERATED}" COPYONLY)
unset(_METEOR_GL3_TEXT)
unset(_METEOR_GL3_FOUND)

# ---------------------------------------------------------------------------
# Source file collection
# ---------------------------------------------------------------------------
# GLOB_RECURSE replaces the old manual file lists.
#
# CONFIGURE_DEPENDS re-runs each glob on every build, so files added
# anywhere under these folders (including existing subfolders) are picked
# up without a manual re-configure. The CMAKE_CONFIGURE_DEPENDS property
# below only watches the top-level folders, which misses those.
# ---------------------------------------------------------------------------

file(GLOB_RECURSE CORE_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/src/core/*.cpp"
        "${CMAKE_SOURCE_DIR}/src/core/*.h"
)

# Files at src/ root that are not under src/core/
list(APPEND CORE_SOURCES
        src/main.cpp
        src/default_engine_icon_paths.h
        ${RMLUI_GL3_GENERATED}          # RmlUi's GL3 renderer, adapted (see the RmlUi section)
)

file(GLOB_RECURSE EDITOR_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/src/editor/*.cpp"
        "${CMAKE_SOURCE_DIR}/src/editor/*.h"
)

file(GLOB_RECURSE PLAYER_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/src/player/*.cpp"
        "${CMAKE_SOURCE_DIR}/src/player/*.h"
)

# Force CMake to re-configure when files are added or removed
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/src/core"
        "${CMAKE_SOURCE_DIR}/src/editor"
        "${CMAKE_SOURCE_DIR}/src/player"
)

# ---------------------------------------------------------------------------
# Shared core (meteor_core)
# ---------------------------------------------------------------------------
# The editor and the player both contain all of src/core. Everything in it
# that is the same for both is compiled once, into this object library, and
# linked into both executables (it used to be compiled once for each).
#
# A core .cpp that tests METEOR_EDITOR, METEOR_PLAYER, EDITOR_APPLICATION or
# PLAYER_APPLICATION differs per executable, so it is compiled into each one
# instead (CORE_PER_TARGET_SOURCES). The split is made by scanning the files
# here, at configure time; CheckSharedCore stops the build if a shared file
# starts using those defines later, until CMake is re-run.
#
# Headers must not put data members or virtual functions under those
# defines: shared and per-executable code would disagree on the class
# layout. Inline helpers under #if METEOR_EDITOR are fine.
# ---------------------------------------------------------------------------
set(METEOR_TARGET_DEFINES_REGEX "METEOR_EDITOR|METEOR_PLAYER|EDITOR_APPLICATION|PLAYER_APPLICATION")

set(CORE_SHARED_SOURCES)
set(CORE_SHARED_CPP)
set(CORE_PER_TARGET_SOURCES)
foreach (_src IN LISTS CORE_SOURCES)
    get_filename_component(_src "${_src}" ABSOLUTE)
    if (_src MATCHES "\\.cpp$")
        file(STRINGS "${_src}" _hits REGEX "${METEOR_TARGET_DEFINES_REGEX}" LIMIT_COUNT 1)
        if (_hits)
            list(APPEND CORE_PER_TARGET_SOURCES "${_src}")
            continue()
        endif()
        list(APPEND CORE_SHARED_CPP "${_src}")
    endif()
    list(APPEND CORE_SHARED_SOURCES "${_src}")
endforeach()

# ---- Precompiled headers ---------------------------------------------------
# Third-party and standard headers that most engine files include. Only
# headers that never change go here: editing a header in the PCH rebuilds
# every file that uses it.
option(METEOR_PRECOMPILED_HEADERS "Use precompiled headers for engine code" ON)

set(METEOR_PCH_HEADERS
        <GL/glew.h>          # must stay first - see meteor_use_pch
        <algorithm>
        <chrono>
        <cstdint>
        <filesystem>
        <functional>
        <map>
        <memory>
        <sstream>
        <string>
        <unordered_map>
        <unordered_set>
        <vector>
        <glm/glm.hpp>
        <glm/gtc/matrix_transform.hpp>
        <glm/gtc/type_ptr.hpp>
        <spdlog/spdlog.h>
        <pugixml.hpp>
)

# meteor_use_pch(<target> [extra headers...])
# GL/glew.h is force-included first into every file (add_compile_options
# above). GCC only uses a precompiled header if it is the first thing a file
# includes, so for targets with a PCH the force-include is removed and glew
# comes in as the PCH's first header instead - same order, same result.
function(meteor_use_pch target)
    if (NOT METEOR_PRECOMPILED_HEADERS)
        return()
    endif()
    get_target_property(_options ${target} COMPILE_OPTIONS)
    if (_options)
        list(REMOVE_ITEM _options "-include" "GL/glew.h")
        set_property(TARGET ${target} PROPERTY COMPILE_OPTIONS "${_options}")
    endif()
    target_precompile_headers(${target} PRIVATE ${METEOR_PCH_HEADERS} ${ARGN})
endfunction()

if (BUILD_EDITOR OR BUILD_PLAYER)
    add_library(meteor_core OBJECT ${CORE_SHARED_SOURCES})

    # Make sol2 type-check every value a script passes to C++, in every
    # build type. Without it, release builds skip the checks, so a wrong
    # argument (e.g. a Lua function where an entity is expected) is
    # reinterpreted as a C++ object and crashes the engine instead of
    # raising a Lua error that names the bad argument.
    target_compile_definitions(meteor_core PUBLIC SOL_ALL_SAFETIES_ON=1)

    target_include_directories(meteor_core PUBLIC "${rmlui_SOURCE_DIR}/Backends")

    # PUBLIC: both executables link everything core uses.
    target_link_libraries(meteor_core PUBLIC
            SFML::Graphics
            SFML::Window
            SFML::System

            ImGui-SFML::ImGui-SFML
            spdlog::spdlog
            glm::glm
            stb

            glew
            assimp::assimp
            pugixml
            serialized_class
            miniaudio
            Jolt
            lua_static
            sol2
            ${METEOR_RMLUI_CORE}
    )

    meteor_use_pch(meteor_core)

    # ---- CheckSharedCore (see cmake/CheckSharedCore.cmake) -----------------
    set(_check_config "${CMAKE_BINARY_DIR}/meteor_core_check_config.cmake")
    set(_check_stamp  "${CMAKE_BINARY_DIR}/meteor_core_check.stamp")
    file(CONFIGURE OUTPUT "${_check_config}" CONTENT [=[
set(METEOR_TARGET_DEFINES_REGEX "@METEOR_TARGET_DEFINES_REGEX@")
set(METEOR_SHARED_CORE_FILES "@CORE_SHARED_CPP@")
set(METEOR_SHARED_CORE_STAMP "@_check_stamp@")
]=] @ONLY)

    add_custom_command(
            OUTPUT "${_check_stamp}"
            COMMAND ${CMAKE_COMMAND} "-DCONFIG=${_check_config}"
                    -P "${CMAKE_SOURCE_DIR}/cmake/CheckSharedCore.cmake"
            DEPENDS ${CORE_SHARED_CPP} "${_check_config}" "${CMAKE_SOURCE_DIR}/cmake/CheckSharedCore.cmake"
            COMMENT "Checking shared core sources..."
            VERBATIM
    )
    add_custom_target(CheckSharedCore DEPENDS "${_check_stamp}")
    add_dependencies(meteor_core CheckSharedCore)
endif()

# The release LTO link: Jolt is built with link-time optimization in Release
# (its INTERPROCEDURAL_OPTIMIZATION option), so linking an executable runs
# GCC's LTO backend. Without -flto=auto at link time it runs on one core
# ("using serial compilation of N LTRANS jobs").
set(METEOR_EXE_LINK_OPTIONS
        "-Wl,--allow-multiple-definition"
        "-mwindows"
        "$<$<CONFIG:Release>:-flto=auto>"
)

# ---------------------------------------------------------------------------
# Editor
# ---------------------------------------------------------------------------
if (BUILD_EDITOR)

    add_executable( ${EDITOR_NAME}

            ${CORE_PER_TARGET_SOURCES}
            ${EDITOR_SOURCES}

            resource.rc
    )

    # Per target, not add_compile_definitions(): that applies to every target
    # in this directory - before or after the call - so with both executables
    # configured, the player was compiled with METEOR_EDITOR=1 (and the
    # editor with METEOR_PLAYER=1), and #if METEOR_EDITOR code shipped in games.
    target_compile_definitions(${EDITOR_NAME} PRIVATE METEOR_EDITOR=1 EDITOR_APPLICATION)

    target_link_libraries(${EDITOR_NAME} PRIVATE
            meteor_core

            imguizmo
            imnodes                    # reference graph window
            ImGuiFileDialog
            ${METEOR_RMLUI_DEBUGGER}   # the editor's UI debugger toggle; never in games
            diff_match_patch           # undo history (editor only)
    )
    target_link_options(${EDITOR_NAME} PRIVATE ${METEOR_EXE_LINK_OPTIONS})

    meteor_use_pch(${EDITOR_NAME} <imgui.h>)
endif()

# ---------------------------------------------------------------------------
# Player
# ---------------------------------------------------------------------------
# No precompiled header: the player only compiles a handful of files itself,
# so building one would cost about as much as it saves.
if (BUILD_PLAYER)
    add_executable( ${PLAYER_NAME}
            ${CORE_PER_TARGET_SOURCES}
            ${PLAYER_SOURCES}

            resource.rc
    )

    target_compile_definitions(${PLAYER_NAME} PRIVATE METEOR_PLAYER=1 PLAYER_APPLICATION)   # see the editor's note

    target_link_libraries(${PLAYER_NAME} PRIVATE meteor_core)

    target_link_options(${PLAYER_NAME} PRIVATE ${METEOR_EXE_LINK_OPTIONS})
endif()

# ---------------------------------------------------------------------------
# Runtime DLLs next to the executables
# ---------------------------------------------------------------------------
# bin/ has to run on a machine without MSYS2. After each link,
# cmake/CopyRuntimeDlls.cmake reads the executable's imports and copies in
# every DLL it needs that isn't part of Windows: the ones built here (glew,
# assimp) and the MinGW C++ runtime from the compiler's folder
# (libstdc++-6.dll, libgcc_s_seh-1.dll, libwinpthread-1.dll today). Nothing is
# listed by hand - a new dependency is found automatically.
#
# (Linking the C++ runtime statically would remove those three, but assimp
# is a DLL with its own copy of it - two C++ runtimes across one DLL boundary.)
get_filename_component(METEOR_COMPILER_BIN_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)

function(meteor_copy_runtime_dlls target)
    # The DLLs built here go through a file, one per line, rather than on the
    # command line: post-build steps run through cmd.exe, which would take a
    # separator like '|' as a pipe.
    set(_list_file "${CMAKE_BINARY_DIR}/runtime_dlls/${target}.txt")
    file(GENERATE OUTPUT "${_list_file}"
            CONTENT "$<JOIN:$<TARGET_RUNTIME_DLLS:${target}>,\n>\n")

    add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND}
                    "-DEXE=$<TARGET_FILE:${target}>"
                    "-DPROJECT_DLLS_FILE=${_list_file}"
                    "-DSEARCH_DIR=${METEOR_COMPILER_BIN_DIR}"
                    "-DOBJDUMP=${CMAKE_OBJDUMP}"
                    -P "${CMAKE_SOURCE_DIR}/cmake/CopyRuntimeDlls.cmake"
            COMMENT "Copying runtime DLLs next to ${target}"
            VERBATIM
    )
endfunction()

if (WIN32)
    if (BUILD_EDITOR)
        meteor_copy_runtime_dlls(${EDITOR_NAME})
    endif()
    if (BUILD_PLAYER)
        meteor_copy_runtime_dlls(${PLAYER_NAME})
    endif()
endif()

# ---------------------------------------------------------------------------
# Lua Binding Generator (must come AFTER targets are defined)
# ---------------------------------------------------------------------------
include(src/tools/lua_binding_generator/cmake/LuaBindingGenerator.cmake)

# ---------------------------------------------------------------------------
# Meteor Launcher (WPF, Windows). Uses DOTNET_EXECUTABLE from above and
# copies MeteorLauncher.exe into bin/ next to the editor.
# ---------------------------------------------------------------------------
include(src/tools/launcher/cmake/MeteorLauncher.cmake)

# ---------------------------------------------------------------------------
# Common Defines
# ---------------------------------------------------------------------------
add_compile_definitions(
        #VERBOSE_LOGGING=1
)


# ---------------------------------------------------------------------------
# Platform-specific
# ---------------------------------------------------------------------------
if (APPLE)
    find_library(COREGRAPHICS_LIBRARY CoreGraphics)
    target_link_libraries(${EDITOR_NAME} PRIVATE ${COREGRAPHICS_LIBRARY})
endif()

if (UNIX AND NOT APPLE)
    find_package(X11 REQUIRED)
    target_link_libraries(${EDITOR_NAME} PRIVATE X11)
endif()

# ---------------------------------------------------------------------------
# Copy system
# ---------------------------------------------------------------------------

set(DEST_COPY_DIR "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
function(add_copy_post_build target_name source_dir)
    add_custom_command(TARGET ${target_name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E echo "Copying assets for ${target_name}..."

            COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${source_dir}"
            "${DEST_COPY_DIR}"

            VERBATIM
    )
endfunction()

set(COMMON_SOURCE_COPY_DIR "${CMAKE_SOURCE_DIR}/post-build-copy-to-bin/common")
set(EDITOR_SOURCE_COPY_DIR "${CMAKE_SOURCE_DIR}/post-build-copy-to-bin/editor")


if (CMAKE_VERSION VERSION_GREATER_EQUAL 3.26)
    set(COMMON_COPY_MODE copy_directory_if_different)
else()
    set(COMMON_COPY_MODE copy_directory)
endif()

add_custom_target(CopyCommonAssets ALL
        COMMAND ${CMAKE_COMMAND} -E ${COMMON_COPY_MODE}
        "${COMMON_SOURCE_COPY_DIR}"
        "${DEST_COPY_DIR}"
        COMMENT "Copying common assets to ${DEST_COPY_DIR}"
        VERBATIM
)

if (BUILD_EDITOR)
    add_dependencies(${EDITOR_NAME} CopyCommonAssets)
    add_copy_post_build(${EDITOR_NAME} ${EDITOR_SOURCE_COPY_DIR})
endif()

if (BUILD_PLAYER)
    add_dependencies(${PLAYER_NAME} CopyCommonAssets)
endif()

# ---------------------------------------------------------------------------
# Copy meteor_api.lua to the runtime symbols directory for IDE intellisense
# ---------------------------------------------------------------------------
set(SYMBOLS_DIR "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/.engine_data/scripting/symbols/lua")

add_custom_command(
        TARGET GenerateLuaBindings POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${SYMBOLS_DIR}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${BINDING_OUTPUT_DIR}/meteor_api.lua"
        "${SYMBOLS_DIR}/meteor_api.lua"
        COMMENT "Copying meteor_api.lua to .engine_data/scripting/symbols/lua"
        VERBATIM
)