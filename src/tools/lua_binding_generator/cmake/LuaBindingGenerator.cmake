# ---------------------------------------------------------------------------
# Lua Binding Generator
# ---------------------------------------------------------------------------
# Runs the C# binding generator as a pre-build step.
# If the generator finds validation errors (e.g. a SCRIPT_BIND_REF_PROP
# referencing a type that is not SCRIPT_BIND_CLASS), it exits non-zero
# and the build stops before the C++ compiler runs.
#
# Output: one <Type>.binding.h per bound type, compiled through
# METEOR_BINDING_SHARDS binding_shard_<n>.generated.cpp files (so the sol2
# bindings build in parallel instead of as one 20-minute file), and
# binding_registry.generated.h, which registers them all. The generator only
# rewrites files whose content changed, so a header edit that doesn't affect
# the bindings recompiles nothing here.
#
# Dependencies: .NET 10 SDK (dotnet CLI must be on PATH)
# ---------------------------------------------------------------------------

find_program(DOTNET_EXECUTABLE dotnet REQUIRED)

set(BINDING_GENERATOR_DIR  "${CMAKE_SOURCE_DIR}/src/tools/lua_binding_generator")
set(BINDING_OUTPUT_DIR     "${CMAKE_BINARY_DIR}/generated/bindings")
set(BINDING_STUB_DIR       "${BINDING_GENERATOR_DIR}/stubs")
set(BINDING_TOOL_PUBLISH   "${CMAKE_BINARY_DIR}/tools/binding-generator")
set(BINDING_TOOL_EXE       "${BINDING_TOOL_PUBLISH}/MeteorBindingGenerator.exe")

set(METEOR_BINDING_SHARDS 16 CACHE STRING
        "Number of .cpp files the generated Lua bindings are split into (built in parallel)")

set(BINDING_REGISTRY_HEADER "${BINDING_OUTPUT_DIR}/binding_registry.generated.h")
set(BINDING_SHARD_SOURCES)
math(EXPR _last_shard "${METEOR_BINDING_SHARDS} - 1")
foreach (_shard RANGE ${_last_shard})
    list(APPEND BINDING_SHARD_SOURCES "${BINDING_OUTPUT_DIR}/binding_shard_${_shard}.generated.cpp")
endforeach()

# ---------------------------------------------------------------------------
# Step 1: Publish the tool (only re-runs when tool source changes)
# ---------------------------------------------------------------------------
# Self-contained publish flattens all native deps (libclang, libClangSharp)
# into a single directory so the exe runs without DLL resolution issues.
# ---------------------------------------------------------------------------

file(GLOB_RECURSE BINDING_TOOL_SOURCES
        "${BINDING_GENERATOR_DIR}/src/*.cs"
        "${BINDING_GENERATOR_DIR}/LuaBindingGenerator.csproj"
)

add_custom_command(
        OUTPUT "${BINDING_TOOL_EXE}"
        COMMAND ${DOTNET_EXECUTABLE} publish
        "${BINDING_GENERATOR_DIR}/LuaBindingGenerator.csproj"
        -c Release -r win-x64 --self-contained
        --nologo -v quiet
        -o "${BINDING_TOOL_PUBLISH}"
        DEPENDS ${BINDING_TOOL_SOURCES}
        COMMENT "Building Lua binding generator..."
        VERBATIM
)

add_custom_target(BuildLuaBindingGenerator
        DEPENDS "${BINDING_TOOL_EXE}"
)

# ---------------------------------------------------------------------------
# Step 2: Run the tool (re-runs when any engine header changes)
# ---------------------------------------------------------------------------

file(GLOB_RECURSE BINDING_INPUT_HEADERS "${CMAKE_SOURCE_DIR}/src/*.h")

# Ninja only rebuilds what depends on an output whose timestamp changed
# (CMake marks custom commands restat), so the unchanged files the generator
# leaves alone don't trigger recompiles.
add_custom_command(
        OUTPUT "${BINDING_REGISTRY_HEADER}" ${BINDING_SHARD_SOURCES}
        COMMAND "${BINDING_TOOL_EXE}"
        "--source-dir"  "${CMAKE_SOURCE_DIR}/src"
        "--output-dir"  "${BINDING_OUTPUT_DIR}"
        "--stub-dir"    "${BINDING_STUB_DIR}"
        "--shard-count" "${METEOR_BINDING_SHARDS}"
        DEPENDS
        "${BINDING_TOOL_EXE}"
        ${BINDING_INPUT_HEADERS}
        COMMENT "Generating Lua bindings..."
        VERBATIM
)

add_custom_target(GenerateLuaBindings
        DEPENDS "${BINDING_REGISTRY_HEADER}" ${BINDING_SHARD_SOURCES}
)

# ---------------------------------------------------------------------------
# Wire up to engine targets
# ---------------------------------------------------------------------------

# The shards are compiled once, as part of meteor_core (CMakeLists.txt), and
# reach both executables through it.
if (TARGET meteor_core)
    target_sources(meteor_core PRIVATE "${BINDING_REGISTRY_HEADER}" ${BINDING_SHARD_SOURCES})
    target_include_directories(meteor_core PUBLIC "${BINDING_OUTPUT_DIR}")
    add_dependencies(meteor_core GenerateLuaBindings)

    # -g1 (line tables only) instead of full debug info: full -g on sol2's
    # template instantiations is what made these files slow in Debug, and no
    # one steps through generated binding code.
    #
    # No precompiled header: it is built with full -g, which -g1 files
    # can't share. The PCH is also what brings in GL/glew.h for meteor_core
    # (see meteor_use_pch), so it is force-included here instead.
    set(_shard_options "$<$<CONFIG:Debug,RelWithDebInfo>:-g1>")
    # Two separate items: the SHELL: prefix is not understood in a source
    # file's COMPILE_OPTIONS and reaches the compiler as one quoted argument.
    # (No risk of CMake merging the duplicate "-include": meteor_core's own
    # -include was removed by meteor_use_pch.)
    if (METEOR_FORCE_INCLUDE_GLEW AND METEOR_PRECOMPILED_HEADERS)
        list(PREPEND _shard_options "-include" "GL/glew.h")
    endif()
    set_source_files_properties(${BINDING_SHARD_SOURCES} PROPERTIES
            SKIP_PRECOMPILE_HEADERS ON
            COMPILE_OPTIONS "${_shard_options}"
    )
endif()
