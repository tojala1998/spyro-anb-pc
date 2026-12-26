cmake_minimum_required(VERSION 3.20)

# ============================================================================
# Spyro A New Beginning (Xbox) - Static Recompilation
#
# Copy this template to your game project root and customize:
#   1. Change the project name below
#   2. Set XBOXRECOMP_DIR to where you cloned xboxrecomp
#   3. Adjust source file lists as you add game-specific code
#   4. Add any game-specific compile definitions or link libraries
# ============================================================================

project(spyro_anb_recomp C CXX RC)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The C runtime linked in, so the release runs without the Visual C++
# Redistributable installed. Set before any target, the toolkit's included.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

# Common definitions
add_compile_definitions(
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

# ── xboxrecomp toolkit ──────────────────────────────────────────
#
# Option A: xboxrecomp as a subdirectory (simplest)
#   Place xboxrecomp/ next to your game project and use a relative path.
#
# Option B: find_package (if you install xboxrecomp system-wide)
#   find_package(xboxrecomp REQUIRED)
#
# Adjust this path to point to your xboxrecomp clone:
set(XBOXRECOMP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../xboxrecomp" CACHE PATH
    "Path to the xboxrecomp toolkit root directory")

# Add xboxrecomp as a subdirectory -- this builds all 6 runtime libraries
# and provides the 'xboxrecomp' umbrella target to link against.
add_subdirectory(${XBOXRECOMP_DIR} ${CMAKE_BINARY_DIR}/xboxrecomp)

# ── RmlUi, for the in-game settings menu ────────────────────────
#
# Downloaded into the build folder at configure time: FreeType 2.14.3 (FTL) and
# RmlUi 6.3 (MIT), each checked against its hash. The menu is a library of its
# own, so none of their settings reach the recompiled code.
include(FetchContent)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
foreach(dep ZLIB BZIP2 PNG HARFBUZZ BROTLI)
    set(FT_DISABLE_${dep} ON CACHE BOOL "" FORCE)
endforeach()
FetchContent_Declare(freetype
    URL https://github.com/freetype/freetype/archive/0a0221a1347e2f1e07c395263540026e9a0aa7c7.tar.gz
    URL_HASH SHA256=11cd478953fc1d382f20a233b8e2aed6c31b47cbf0568c4bdb3334bcc1550698)
FetchContent_MakeAvailable(freetype)
if(NOT TARGET Freetype::Freetype)
    add_library(Freetype::Freetype ALIAS freetype)      # what RmlUi looks for
endif()
set(RMLUI_SAMPLES OFF CACHE BOOL "" FORCE)
set(RMLUI_FONT_ENGINE "freetype" CACHE STRING "" FORCE)
set(RMLUI_PRECOMPILED_HEADERS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(RmlUi
    URL https://github.com/mikke89/RmlUi/archive/ba95ffe8bfb6370efb2cdcca927eaad4710c5413.tar.gz
    URL_HASH SHA256=1541ef5577115e9368f8ed389b29f0925ef6572f326a33d378ea16c3cfa2cde8)
FetchContent_MakeAvailable(RmlUi)

add_library(spyro_menu STATIC
    src/menu.cpp
    ${rmlui_SOURCE_DIR}/Backends/RmlUi_Renderer_DX11.cpp
)
target_include_directories(spyro_menu PRIVATE
    src
    ${XBOXRECOMP_DIR}/include
    ${XBOXRECOMP_DIR}/src
    ${XBOXRECOMP_DIR}/src/input
    ${rmlui_SOURCE_DIR}/Backends
)
target_link_libraries(spyro_menu PUBLIC RmlUi::RmlUi PRIVATE xboxrecomp d3d11 dxguid d3dcompiler)
if(MSVC)
    target_compile_options(spyro_menu PRIVATE /utf-8 /EHsc)
endif()

# ── Recompiled game executable ──────────────────────────────────

# Collect generated recompiled code.
# The recomp pipeline outputs files into src/recomp/gen/.
# With --split 1000, you get gen_0000.c, gen_0001.c, etc.
# CONFIGURE_DEPENDS so re-running the recompiler picks up added/removed files
# without a manual re-configure. A plain GLOB is evaluated once at configure
# time, so a newly generated file (an extra chunk, recomp_stubs_unresolved.c)
# is silently left out of the build and shows up as unresolved externals.
file(GLOB RECOMP_GEN_SOURCES CONFIGURE_DEPENDS "src/recomp/gen/*.c")

# Core game sources
set(GAME_SOURCES
    src/main.c
    src/recomp_manual.c
    src/gpu_backend.c
    src/gpu_vsh.c
    src/gpu_post.c
    src/game_link.c
    src/framerate.c
    src/extras.c
    src/fights.c
    src/fight_saves.c
    src/save_settings.c
    src/backup.c
    src/shot.c
    src/dev.c
    src/perf.c
    src/settings.c
    src/prompts.c
    src/text_pc.c
    src/sampler.c
    src/setup.c
    src/import.c
    src/dubs.c
    src/game.rc
    src/app.manifest
    # Add game-specific sources here, e.g.:
    # src/asset_loader.c
    # src/custom_renderer.c
)

# The recomp pipeline also generates a dispatch header and function declarations.
# These are included by the generated .c files:
#   src/recomp/gen/recomp_funcs.h    - extern declarations for all recompiled functions
#   src/recomp/recomp_dispatch.h     - binary search dispatch table
#   src/recomp/recomp_types.h        - register model, ICALL macros, MEM helpers

# Generated functions that src/framerate.c, src/fights.c, src/fight_saves.c, src/extras.c, src/save_settings.c and src/game_link.c stand in for. If one moves to
# another file the link fails, and this has to follow it.
set(GEN ${CMAKE_CURRENT_SOURCE_DIR}/src/recomp/gen)
set_source_files_properties(${GEN}/recomp_0006.c PROPERTIES COMPILE_DEFINITIONS sub_00026030=gen_00026030)
set_source_files_properties(${GEN}/recomp_0007.c PROPERTIES COMPILE_DEFINITIONS sub_0003A700=gen_0003A700)
set_source_files_properties(${GEN}/recomp_0019.c PROPERTIES COMPILE_DEFINITIONS sub_000ED1D0=gen_000ED1D0)
set_source_files_properties(${GEN}/recomp_0022.c PROPERTIES COMPILE_DEFINITIONS "sub_0014B010=gen_0014B010;sub_0014B1B0=gen_0014B1B0")
set_source_files_properties(${GEN}/recomp_0024.c PROPERTIES COMPILE_DEFINITIONS sub_001614A0=gen_001614A0)
set_source_files_properties(${GEN}/recomp_0035.c PROPERTIES COMPILE_DEFINITIONS sub_00213440=gen_00213440)
set_source_files_properties(${GEN}/recomp_0036.c PROPERTIES COMPILE_DEFINITIONS sub_00220710=gen_00220710)
set_source_files_properties(${GEN}/recomp_0037.c PROPERTIES COMPILE_DEFINITIONS sub_0022A5D0=gen_0022A5D0)
set_source_files_properties(${GEN}/recomp_0038.c PROPERTIES COMPILE_DEFINITIONS "sub_00233FF0=gen_00233FF0;sub_0023B950=gen_0023B950;sub_0023B180=gen_0023B180;sub_0023BE80=gen_0023BE80")
set_source_files_properties(${GEN}/recomp_0045.c PROPERTIES COMPILE_DEFINITIONS "sub_00279340=gen_00279340;sub_00280DA0=gen_00280DA0")
set_source_files_properties(${GEN}/recomp_0047.c PROPERTIES COMPILE_DEFINITIONS sub_00297FE0=gen_00297FE0)
set_source_files_properties(${GEN}/recomp_0051.c PROPERTIES COMPILE_DEFINITIONS sub_002E1E91=gen_002E1E91)

set_source_files_properties(${GEN}/recomp_0006.c ${GEN}/recomp_0011.c ${GEN}/recomp_0022.c ${GEN}/recomp_0053.c ${GEN}/recomp_0054.c PROPERTIES COMPILE_OPTIONS /FI${CMAKE_CURRENT_SOURCE_DIR}/src/redirect.h)

add_executable(${PROJECT_NAME} WIN32
    ${GAME_SOURCES}
    ${RECOMP_GEN_SOURCES}
)

# The .rc pulls these in by name, which the build can't see for itself.
file(GLOB UI_FILES CONFIGURE_DEPENDS res/ui/*.ttf res/ui/*.rcss src/smaa/*.hlsl)
set_source_files_properties(src/game.rc PROPERTIES OBJECT_DEPENDS "${UI_FILES}")

# Link against the xboxrecomp umbrella target (all 6 runtime libraries)
target_link_libraries(${PROJECT_NAME} PRIVATE spyro_menu xboxrecomp)

# Include paths for generated recomp headers
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/recomp
    ${XBOXRECOMP_DIR}/include
    ${XBOXRECOMP_DIR}/src/input
)

# Windows SDK libraries needed at link time
target_link_libraries(${PROJECT_NAME} PRIVATE
    d3d11
    dxgi
    dxguid
    d3dcompiler
    $<IF:$<BOOL:${MINGW}>,xinput1_4,xinput>   # see src/input/CMakeLists.txt
    winmm
    shcore
    windowscodecs
    comctl32
    bcrypt
    ole32
    uuid
    shell32
    # Lets the fault handler resolve the host RIP back to the generated
    # function's symbol, i.e. to the guest function that faulted.
    dbghelp
)

# MSVC-specific: large address aware, increase section limit for big generated files
if(MSVC)
    target_link_options(${PROJECT_NAME} PRIVATE
        /LARGEADDRESSAWARE
    )
    # The generated code files can be very large. Increase object file section limit.
    target_compile_options(${PROJECT_NAME} PRIVATE /bigobj)
    # A .pdb beside the build, so that profiles and crash dumps name functions.
    target_link_options(${PROJECT_NAME} PRIVATE /DEBUG /OPT:REF /OPT:ICF /PDBALTPATH:%_PDB%)
endif()

# ── Game-specific additions ─────────────────────────────────────
#
# Add any game-specific libraries, loaders, or custom renderers below.
# Examples:
#
# # Custom texture loader for your game's format
# target_sources(${PROJECT_NAME} PRIVATE src/texture_loader.c)
#
# # If your game uses RenderWare, you may need a RW bridge layer
# target_sources(${PROJECT_NAME} PRIVATE src/rw_bridge.c)
#
# # Additional compile definitions for debugging
# target_compile_definitions(${PROJECT_NAME} PRIVATE
#     ENABLE_ICALL_TRACE=1
#     VERBOSE_KERNEL_LOG=1
# )
