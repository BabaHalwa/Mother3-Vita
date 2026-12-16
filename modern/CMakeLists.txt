cmake_minimum_required(VERSION 3.20)
project(Mother3ModernVita LANGUAGES C CXX)
if(NOT VITA)
    message(FATAL_ERROR "Use the VitaSDK CMake toolchain.")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include("$ENV{VITASDK}/share/vita.cmake")
get_filename_component(repo "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(engine "${repo}/audit-src/mstan-hybrid")
set(frontend "${repo}/src/vita")
set(vita2d "${repo}/audit-src/libvita2d/libvita2d")
set(MOTHER3_MODERN_AOT_DIR "" CACHE PATH "Private modern GBARecomp corpus")
option(MOTHER3_MODERN_SYNTHETIC "Build the synthetic benchmark instead of the cartridge app" OFF)
find_package(Git REQUIRED)
execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${engine}" rev-parse HEAD
    OUTPUT_VARIABLE revision OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT revision STREQUAL d9c51c42d696b36479aedd242ed6f15dc48a5ff1)
    message(FATAL_ERROR "Run modern/prepare.sh for the pinned upstream.")
endif()
set(GBARECOMP_EMBEDDED ON CACHE BOOL "" FORCE)
set(GBARECOMP_BUILD_PROFILE review CACHE STRING "" FORCE)
set(GBARECOMP_EXECUTION_PROFILE hle CACHE STRING "" FORCE)
set(GBARECOMP_NATIVE_REGIONS OFF CACHE BOOL "" FORCE)
set(GBARECOMP_GENERATED_BIOS_DIR "${CMAKE_CURRENT_BINARY_DIR}/native-bios" CACHE PATH "" FORCE)
add_subdirectory("${engine}" engine EXCLUDE_FROM_ALL)
target_compile_definitions(recomp_persistence_core PRIVATE SSIZE_MAX=INT_MAX)
if(NOT GBARECOMP_PICTURE_BACKEND STREQUAL "android-legacy")
    message(FATAL_ERROR "Run modern/prepare.sh to enable the Vita software scanline policy.")
endif()
include("${engine}/cmake/GbaRuntimeTargets.cmake")

set_target_properties(gbarecomp_armv4t gbarecomp_gba gbarecomp_runtime gbarecomp_debug
    gbarecomp_rom_input PROPERTIES POSITION_INDEPENDENT_CODE OFF)
get_target_property(runtime_sources gbarecomp_runtime SOURCES)
list(REMOVE_ITEM runtime_sources src/runtime/host_window.cpp
    src/runtime/overlay_compile.cpp src/runtime/overlay_loader.cpp src/runtime/overlay_emit.cpp)
set_property(TARGET gbarecomp_runtime PROPERTY SOURCES "${runtime_sources}")
foreach(property LINK_LIBRARIES INTERFACE_LINK_LIBRARIES)
    get_target_property(libraries gbarecomp_runtime ${property})
    list(REMOVE_ITEM libraries gbarecomp_recompile_core gbarecomp_heal_gate)
    set_property(TARGET gbarecomp_runtime PROPERTY ${property} "${libraries}")
endforeach()
get_target_property(debug_sources gbarecomp_debug SOURCES)
list(REMOVE_ITEM debug_sources src/debug/tcp_debug_server.cpp)
set_property(TARGET gbarecomp_debug PROPERTY SOURCES "${debug_sources}")
target_sources(gbarecomp_debug PRIVATE "${frontend}/tcp_disabled.cpp")
target_compile_definitions(gbarecomp_debug PRIVATE MOTHER3_MODERN_HLE=1)

# Modern source and source-level HLE definitions stay paired. Vita Newlib
# does not implement the z printf modifier and ARM32 size_t is unsigned int.
foreach(source IN ITEMS runtime.cpp runtime_bus_bridge.cpp runtime_arm_default_aborts.cpp)
    set(relative "src/runtime/${source}")
    set(original "${engine}/${relative}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${original}")
    file(READ "${original}" source_text)
    string(REPLACE "%zu" "%u" source_text "${source_text}")
    if(source STREQUAL "runtime.cpp")
        set(anchor "auto step_once = [&]() -> bool {")
        set(replacement "${anchor}\n        vita::modern::CpuTimer timer;")
        string(REPLACE "runtime_dispatch(g_cpu.R[15]);"
            "vita::modern::DispatchBoundary boundary;\n            runtime_dispatch(g_cpu.R[15]);"
            source_text "${source_text}")
    elseif(source STREQUAL "runtime_bus_bridge.cpp")
        string(REPLACE "extern \"C\" bool runtime_should_yield(void) {"
            "extern \"C\" bool runtime_should_yield(void) {\n    if (vita::modern::should_unwind_stack()) return true;"
            source_text "${source_text}")
        set(anchor "try { return runtime_block_boundary(pending_cycles) ? 1 : 0; }")
        set(replacement "try {
        if (runtime_block_boundary(pending_cycles)) return 1;
        if (!g_runtime_slow_path && remaining > 1) {
            ++vita::modern::blocks_accepted;
            vita::modern::batch_slots_accepted += remaining;
        }
        return 0;
    }")
    else()
        unset(anchor)
    endif()
    if(DEFINED anchor)
        string(FIND "${source_text}" "${anchor}" anchor_at)
        if(anchor_at EQUAL -1)
            message(FATAL_ERROR "Telemetry hook moved in ${source}.")
        endif()
        string(REPLACE "${anchor}" "${replacement}" source_text "${source_text}")
    endif()
    set(adapted "${CMAKE_CURRENT_BINARY_DIR}/${source}")
    file(CONFIGURE OUTPUT "${adapted}" CONTENT
        "#include <cstddef>\n#include <type_traits>\nstatic_assert(std::is_same_v<std::size_t, unsigned int>);\n#include \"@CMAKE_CURRENT_SOURCE_DIR@/telemetry.h\"\n#include \"@CMAKE_CURRENT_SOURCE_DIR@/dispatch_boundary.h\"\n@source_text@" @ONLY)
    get_property(defines SOURCE "${original}" TARGET_DIRECTORY gbarecomp_runtime PROPERTY COMPILE_DEFINITIONS)
    set_property(SOURCE "${adapted}" TARGET_DIRECTORY gbarecomp_runtime PROPERTY COMPILE_DEFINITIONS "${defines}")
    get_target_property(runtime_sources gbarecomp_runtime SOURCES)
    list(REMOVE_ITEM runtime_sources "${relative}")
    set_property(TARGET gbarecomp_runtime PROPERTY SOURCES "${runtime_sources}")
    target_sources(gbarecomp_runtime PRIVATE "${adapted}")
endforeach()
target_sources(gbarecomp_runtime PRIVATE "${frontend}/overlay_disabled.cpp"
    "${frontend}/host_window.cpp" "${frontend}/audio_output.cpp")
target_compile_definitions(gbarecomp_runtime PRIVATE MOTHER3_MODERN_HLE=1)
set_property(SOURCE "${frontend}/host_window.cpp" TARGET_DIRECTORY gbarecomp_runtime
    APPEND PROPERTY INCLUDE_DIRECTORIES "${vita2d}/include" "${CMAKE_CURRENT_SOURCE_DIR}")

if(NOT MOTHER3_MODERN_AOT_DIR OR NOT EXISTS "${MOTHER3_MODERN_AOT_DIR}/dispatch_table.cpp")
    message(FATAL_ERROR "Set MOTHER3_MODERN_AOT_DIR to a private modern HLE corpus.")
endif()
if(NOT MOTHER3_MODERN_SYNTHETIC)
    file(READ "${MOTHER3_MODERN_AOT_DIR}/rom.sha256" hash)
    string(STRIP "${hash}" hash)
    if(NOT hash STREQUAL "2a5f0177cf5a69848d13a3d0997208686c650ed77e81bf0733c77dc5b4249aef")
        message(FATAL_ERROR "The private corpus must target English v1.3a.")
    endif()
endif()
gbarecomp_collect_generated_sources(corpus DIRECTORY "${MOTHER3_MODERN_AOT_DIR}")
file(STRINGS "${MOTHER3_MODERN_AOT_DIR}/recompiled_000.cpp" batch_marker
    REGEX "runtime_instruction_run_block_boundary" LIMIT_COUNT 1)
if(NOT batch_marker)
    message(FATAL_ERROR "The corpus must be emitted by the modern HLE generator.")
endif()
add_executable(mother3-modern main.cpp ${corpus})
if(MOTHER3_MODERN_SYNTHETIC)
    file(STRINGS "${MOTHER3_MODERN_AOT_DIR}/rom.sha1" synthetic_sha1 LIMIT_COUNT 1)
    target_compile_definitions(mother3-modern PRIVATE MOTHER3_MODERN_SYNTHETIC
        MOTHER3_MODERN_FIXTURE_SHA1="${synthetic_sha1}")
    set(fixture_file FILE "${MOTHER3_MODERN_AOT_DIR}/fixture.gba" "fixture.gba")
endif()
target_compile_options(mother3-modern PRIVATE -O2 -g0 -mtune=cortex-a9)
set_property(SOURCE ${corpus} APPEND PROPERTY COMPILE_OPTIONS -fno-strict-aliasing)
target_include_directories(mother3-modern PRIVATE "${frontend}" "${engine}/src/armv4t"
    "${engine}/src/gba" "${engine}/src/runtime")
target_link_gbarecomp_runtime_stack(mother3-modern)
target_link_libraries(mother3-modern PRIVATE "${vita2d}/libvita2d.a" SceAudio_stub SceCtrl_stub
    SceDisplay_stub SceGxm_stub SceIofilemgr_stub SceKernelThreadMgr_stub SceLibKernel_stub
    SceSysmem_stub SceSysmodule_stub SceAppMgr_stub SceCommonDialog_stub pthread)
vita_create_self(modern-eboot.bin mother3-modern)
if(MOTHER3_MODERN_SYNTHETIC)
    set(vpk_title M3VT00005)
    set(vpk_name "GBA Modern HLE Fixture")
else()
    set(vpk_title M3VT00004)
    set(vpk_name "Mother3 Vita Modern HLE")
endif()
vita_create_vpk(mother3-modern.vpk ${vpk_title} modern-eboot.bin
    VERSION "01.00" NAME "${vpk_name}"
    FILE "${repo}/CREDITS.md" "credits.md"
    FILE "${engine}/LICENSE" "licenses/gbarecomp.txt"
    FILE "${engine}/THIRD_PARTY_ATTRIBUTION.md" "licenses/attribution.md"
    FILE "${engine}/third_party/MPL-2.0.txt" "licenses/MPL-2.0.txt"
    FILE "${engine}/external/arm-recomp-core/LICENSE" "licenses/arm-recomp-core.txt"
    FILE "${vita2d}/../LICENSE" "licenses/vita2d.txt"
    ${fixture_file})
