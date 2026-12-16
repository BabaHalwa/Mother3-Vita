cmake_minimum_required(VERSION 3.20)
project(Mother3Vita LANGUAGES C CXX)

if(NOT VITA)
    message(FATAL_ERROR "Use the VitaSDK toolchain file for this project.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include("$ENV{VITASDK}/share/vita.cmake")

# The SDK packaging macro appends its file list in the caller's scope.
function(mother3_create_vpk)
    vita_create_vpk(${ARGV})
endfunction()

set(MOTHER3_UPSTREAM "${CMAKE_CURRENT_SOURCE_DIR}/audit-src/josiahg2502-glitch-Mother3Recomp"
    CACHE PATH "Pinned Mother3Recomp checkout prepared with tools/setup_deps.py")
set(MOTHER3_ENGINE "${MOTHER3_UPSTREAM}/gbarecomp")
if(NOT EXISTS "${MOTHER3_ENGINE}/CMakeLists.txt")
    message(FATAL_ERROR "Prepare the pinned upstream checkout and pass -DMOTHER3_UPSTREAM=<path>.")
endif()
find_package(Git REQUIRED)
function(require_revision directory revision)
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${directory}" rev-parse HEAD
        OUTPUT_VARIABLE actual OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE result)
    if(NOT result EQUAL 0 OR NOT actual STREQUAL revision)
        message(FATAL_ERROR "Expected ${directory} at ${revision}, found '${actual}'.")
    endif()
endfunction()
require_revision("${MOTHER3_UPSTREAM}" d50215580540f08d093c8decc478838f26b7e9ae)
require_revision("${MOTHER3_ENGINE}" e353848ca8e82e7860469a235784a000102e7781)
require_revision("${MOTHER3_ENGINE}/external/arm-recomp-core" 451580e6a6164477a03a93c1e3818eca96a0a015)
set(GBARECOMP_RUNTIME_UI_ROOT "")
set(GBARECOMP_ENABLE_MODS OFF)
set(GBARECOMP_SELFHEAL_RECOMPILE_DEFAULT OFF)
set(GBARECOMP_GENERATED_BIOS_DIR "${CMAKE_CURRENT_BINARY_DIR}/empty-bios"
    CACHE PATH "Optional private generated BIOS directory")
add_subdirectory("${MOTHER3_ENGINE}" engine EXCLUDE_FROM_ALL)
include(cmake/DispatchCounters.cmake)

# VitaSDK packages a fixed executable. The engine's shared-library defaults
# produce R_ARM_BASE_PREL GOT relocations that vita-elf-create cannot convert.
set_target_properties(gbarecomp_armv4t gbarecomp_gba gbarecomp_runtime gbarecomp_debug
    PROPERTIES POSITION_INDEPENDENT_CODE OFF)

# Replace the platform-dependent sources in the pinned target. The upstream
# desktop targets retain their own source selection in a separate configure.
get_target_property(runtime_sources gbarecomp_runtime SOURCES)
list(REMOVE_ITEM runtime_sources src/runtime/runtime.cpp src/runtime/host_window.cpp
    src/runtime/runtime_arm_default_aborts.cpp src/runtime/runtime_bus_bridge.cpp
    src/runtime/overlay_compile.cpp src/runtime/overlay_loader.cpp src/runtime/overlay_emit.cpp)
set_property(TARGET gbarecomp_runtime PROPERTY SOURCES "${runtime_sources}")

# Whole-program interpretation can execute the original BIOS without a
# recompiled BIOS table. Keep the upstream HLE default for other launches.
set(runtime_source "${MOTHER3_ENGINE}/src/runtime/runtime.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${runtime_source}")
file(READ "${runtime_source}" runtime_text)
set(bios_gate "#if !defined(GBARECOMP_HAVE_BIOS_RECOMP)\n    if (!args.bios_hle) {")
string(FIND "${runtime_text}" "${bios_gate}" bios_gate_offset)
if(bios_gate_offset EQUAL -1)
    message(FATAL_ERROR "The pinned runtime BIOS guard changed.")
endif()
string(REPLACE "${bios_gate}"
    "#if !defined(GBARECOMP_HAVE_BIOS_RECOMP)\n    const char* force_interp = std::getenv(\"GBARECOMP_FORCE_INTERP\");\n    if (!args.bios_hle && !(force_interp && force_interp[0] && force_interp[0] != '0')) {"
    runtime_text "${runtime_text}")

# Vita's Newlib lacks C99 printf length modifiers. In a mixed format, an
# unconsumed size argument can be read by the next %s as a string pointer.
string(REPLACE "%zu" "%u" runtime_text "${runtime_text}")
set(aborts_source "${MOTHER3_ENGINE}/src/runtime/runtime_arm_default_aborts.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${aborts_source}")
file(READ "${aborts_source}" aborts_text)
string(REPLACE "%zu" "%u" aborts_text "${aborts_text}")
set(vita_size_check "#include <cstddef>\n#include <type_traits>\nstatic_assert(std::is_same_v<std::size_t, unsigned int>);\n")
set(vita_perf_include "#include \"${CMAKE_CURRENT_SOURCE_DIR}/src/vita/performance.h\"\n")
get_target_property(gba_sources gbarecomp_gba SOURCES)
foreach(source IN ITEMS src/gba/gba_io.cpp src/gba/gba_rtc.cpp src/gba/gba_wireless.cpp)
    list(REMOVE_ITEM gba_sources "${source}")
    set(path "${MOTHER3_ENGINE}/${source}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${path}")
    file(READ "${path}" gba_text)
    string(REPLACE "%zu" "%u" gba_text "${gba_text}")
    get_filename_component(name "${source}" NAME_WE)
    set(output "${CMAKE_CURRENT_BINARY_DIR}/${name}_vita.cpp")
    file(CONFIGURE OUTPUT "${output}" CONTENT "@vita_size_check@@gba_text@" @ONLY)
    list(APPEND gba_sources "${output}")
endforeach()
set_property(TARGET gbarecomp_gba PROPERTY SOURCES "${gba_sources}")
string(REPLACE [[reject_strict_interpreter(entry_pc,"bridge");]]
    [[vita::PhaseTimer bridge_timer(vita::Phase::bridge);
    reject_strict_interpreter(entry_pc,"bridge");]] aborts_text "${aborts_text}")
string(REPLACE [[record_and_log_miss(entry_pc, entry_thumb);]]
    [[if (entry_pc == 0x03006d80u) {
        if (auto* bus = gbarecomp::active_bus()) {
            vita::check_flash_miss(bus->iwram_ptr(), bus->rom_ptr(), bus->rom_size(),
                                   entry_thumb, g_cpu.R[14], g_cpu.R[13]);
        }
    }
    record_and_log_miss(entry_pc, entry_thumb);]] aborts_text "${aborts_text}")
set(aborts_output "${CMAKE_CURRENT_BINARY_DIR}/runtime_aborts_vita.cpp")
file(CONFIGURE OUTPUT "${aborts_output}" CONTENT "@vita_size_check@@vita_perf_include@@aborts_text@" @ONLY)

set(bridge_source "${MOTHER3_ENGINE}/src/runtime/runtime_bus_bridge.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${bridge_source}")
file(READ "${bridge_source}" bridge_text)
string(REPLACE "%zu" "%u" bridge_text "${bridge_text}")
string(REPLACE "ppu->render_scanline(ppu->vcount(),"
    "{\n                vita::PhaseTimer ppu_timer(vita::Phase::ppu);\n                ppu->render_scanline(ppu->vcount(),"
    bridge_text "${bridge_text}")
string(REPLACE "bus->pal_ptr());" "bus->pal_ptr());\n            }" bridge_text "${bridge_text}")
string(REPLACE "++guard_unwinds;" "++guard_unwinds;\n            if (vita::perf.enabled) ++vita::perf.guard_unwinds;"
    bridge_text "${bridge_text}")
string(REPLACE "++forced_unwinds;" "++forced_unwinds;\n                    if (vita::perf.enabled) ++vita::perf.depth_unwinds;"
    bridge_text "${bridge_text}")
string(REPLACE "++stack_unwinds;" "++stack_unwinds;\n                    if (vita::perf.enabled) ++vita::perf.stack_unwinds;"
    bridge_text "${bridge_text}")
set(bridge_output "${CMAKE_CURRENT_BINARY_DIR}/runtime_bus_bridge_vita.cpp")
file(CONFIGURE OUTPUT "${bridge_output}" CONTENT "@vita_size_check@@vita_perf_include@@bridge_text@" @ONLY)

function(vita_startup_checkpoint anchor label)
    string(FIND "${runtime_text}" "${anchor}" offset)
    if(offset EQUAL -1)
        message(FATAL_ERROR "Missing pinned runtime startup checkpoint: ${label}")
    endif()
    string(REPLACE "${anchor}" "vita::startup_checkpoint(\"${label}\");\n    ${anchor}"
        runtime_text "${runtime_text}")
    set(runtime_text "${runtime_text}" PARENT_SCOPE)
endfunction()

vita_startup_checkpoint("if (!bios.load_from_file(args.bios," "loading runtime BIOS")
vita_startup_checkpoint("std::vector<uint8_t> rom;\n    if (!read_file(args.rom," "runtime BIOS loaded, loading ROM")
vita_startup_checkpoint("if (rom.size() < 0xC0" "ROM read complete")
vita_startup_checkpoint("gba::GbaBus bus;" "allocating guest devices")
vita_startup_checkpoint("bus.set_rom(rom.data(), rom.size());" "allocating cartridge memory")
vita_startup_checkpoint("// The MP2K audio shadow re-reads" "cartridge memory ready")
vita_startup_checkpoint("runtime_init(&bus);" "initializing CPU runtime")
vita_startup_checkpoint("reset_recomp_cpu();" "CPU runtime initialized, resetting CPU")
string(REPLACE "gba::GbaPpu ppu;" "gba::GbaPpu ppu;\n    if (vita::perf.no_raster) ppu.set_rasterization_enabled(false);"
    runtime_text "${runtime_text}")
string(REPLACE "auto step_once = [&]() -> bool {"
    "bool first_cpu_step = true;\n    auto step_once = [&]() -> bool {\n        vita::PhaseTimer cpu_timer(vita::Phase::cpu);"
    runtime_text "${runtime_text}")
string(REPLACE "const uint32_t step_pc = g_cpu.R[15] & ~1u;"
    "if (first_cpu_step) {\n            first_cpu_step = false;\n            vita::startup_checkpoint(\"first guest CPU instruction\");\n        }\n        const uint32_t step_pc = g_cpu.R[15] & ~1u;"
    runtime_text "${runtime_text}")
string(REPLACE "auto drain_host_audio = [&]() {"
    "auto drain_host_audio = [&]() {\n        vita::PhaseTimer audio_timer(vita::Phase::audio);"
    runtime_text "${runtime_text}")
string(REPLACE "if (pacer) pacer->wait_for_next_frame(banked_frames);"
    "if (pacer) {\n                        vita::PhaseTimer sync_timer(vita::Phase::sync);\n                        pacer->wait_for_next_frame(banked_frames);\n                    }"
    runtime_text "${runtime_text}")
set(runtime_output "${CMAKE_CURRENT_BINARY_DIR}/runtime_vita.cpp")
file(CONFIGURE OUTPUT "${runtime_output}" CONTENT
    "#include \"@CMAKE_CURRENT_SOURCE_DIR@/src/vita/logging.h\"\n@vita_size_check@@vita_perf_include@@runtime_text@" @ONLY)
if(GBARECOMP_SCANLINE_IMPLEMENTATION STREQUAL "HLE")
    set_source_files_properties("${runtime_output}" TARGET_DIRECTORY gbarecomp_runtime
        PROPERTIES COMPILE_DEFINITIONS GBARECOMP_SCANLINE_HLE=1)
endif()
target_sources(gbarecomp_runtime PRIVATE
    "${runtime_output}"
    "${aborts_output}"
    "${bridge_output}"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/vita/overlay_disabled.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/vita/host_window.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/vita/audio_output.cpp")
foreach(property LINK_LIBRARIES INTERFACE_LINK_LIBRARIES)
    get_target_property(runtime_libraries gbarecomp_runtime ${property})
    list(REMOVE_ITEM runtime_libraries gbarecomp_recompile_core gbarecomp_heal_gate)
    set_property(TARGET gbarecomp_runtime PROPERTY ${property} "${runtime_libraries}")
endforeach()

get_target_property(debug_sources gbarecomp_debug SOURCES)
list(REMOVE_ITEM debug_sources src/debug/tcp_debug_server.cpp)
set_property(TARGET gbarecomp_debug PROPERTY SOURCES "${debug_sources}")
target_sources(gbarecomp_debug PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/vita/tcp_disabled.cpp")

add_library(vita_platform INTERFACE)
target_link_libraries(vita_platform INTERFACE
    SceAudio_stub SceCtrl_stub SceDisplay_stub SceIofilemgr_stub SceKernelThreadMgr_stub
    SceLibKernel_stub SceSysmem_stub pthread)
target_include_directories(vita_platform INTERFACE "${MOTHER3_ENGINE}/src/runtime")

# Compile the same platform frontend for the diagnostic eboot and for the
# cartridge runner. The diagnostic package has no firmware or cartridge data.
add_executable(mother3-vita-diagnostic
    src/vita/diagnostic_main.cpp src/vita/host_window.cpp src/vita/audio_output.cpp
    "${MOTHER3_ENGINE}/src/runtime/host_platform.cpp")
target_link_libraries(mother3-vita-diagnostic PRIVATE vita_platform)
vita_create_self(diagnostic-eboot.bin mother3-vita-diagnostic)
mother3_create_vpk(mother3-vita-diagnostic.vpk M3VT00001 diagnostic-eboot.bin
    VERSION "02.00" NAME "Mother3 Vita Diagnostics"
    FILE "${CMAKE_CURRENT_SOURCE_DIR}/CREDITS.md" "credits.md"
    FILE "${MOTHER3_ENGINE}/LICENSE" "licenses/gbarecomp.txt")

# Explicit private AOT input. The launcher enforces the corresponding cartridge
# SHA-1 after loading it. An empty bootstrap is a link check only.
set(MOTHER3_AOT_DIR "" CACHE PATH "Private directory of generated cartridge translation units")
if(MOTHER3_AOT_DIR)
    if(NOT EXISTS "${MOTHER3_AOT_DIR}/rom.sha256")
        message(FATAL_ERROR "The private corpus must include rom.sha256 from its verified input.")
    endif()
    file(READ "${MOTHER3_AOT_DIR}/rom.sha256" prepared_hash)
    string(STRIP "${prepared_hash}" prepared_hash)
    if(NOT prepared_hash STREQUAL "2a5f0177cf5a69848d13a3d0997208686c650ed77e81bf0733c77dc5b4249aef")
        message(FATAL_ERROR "The prepared corpus does not identify the supported English 1.3a image.")
    endif()
    file(GLOB aot_shards CONFIGURE_DEPENDS "${MOTHER3_AOT_DIR}/recompiled_*.cpp")
    if(NOT aot_shards OR NOT EXISTS "${MOTHER3_AOT_DIR}/dispatch_table.cpp")
        message(FATAL_ERROR "MOTHER3_AOT_DIR must contain shards and dispatch_table.cpp.")
    endif()
    set(aot_sources ${aot_shards} "${MOTHER3_AOT_DIR}/dispatch_table.cpp")
    foreach(optional symbol_map data_symbol_map)
        if(EXISTS "${MOTHER3_AOT_DIR}/${optional}.cpp")
            list(APPEND aot_sources "${MOTHER3_AOT_DIR}/${optional}.cpp")
        endif()
    endforeach()
    set_source_files_properties(${aot_shards} PROPERTIES
        COMPILE_OPTIONS "-O1;-g0;-fno-exceptions;-fno-rtti;-fno-strict-aliasing")
else()
    set(aot_sources "${MOTHER3_UPSTREAM}/src/empty_dispatch_table.cpp")
endif()

add_executable(mother3-vita EXCLUDE_FROM_ALL src/vita/main.cpp ${aot_sources})
target_include_directories(mother3-vita PRIVATE "${MOTHER3_ENGINE}/src/armv4t")
target_link_libraries(mother3-vita PRIVATE "-Wl,--start-group"
    gbarecomp_runtime gbarecomp_debug gbarecomp_gba gbarecomp_armv4t
    "-Wl,--end-group" vita_platform)
target_link_options(mother3-vita PRIVATE "-Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/mother3-vita.map")
if(NOT EXISTS "${GBARECOMP_GENERATED_BIOS_DIR}/bios_recompiled.cpp")
    add_executable(mother3-vita-interpreter EXCLUDE_FROM_ALL src/vita/main.cpp
        "${MOTHER3_UPSTREAM}/src/empty_dispatch_table.cpp")
    target_compile_definitions(mother3-vita-interpreter PRIVATE MOTHER3_INTERPRETER_ONLY=1)
    target_link_libraries(mother3-vita-interpreter PRIVATE "-Wl,--start-group"
        gbarecomp_runtime gbarecomp_debug gbarecomp_gba gbarecomp_armv4t
        "-Wl,--end-group" vita_platform)
    vita_create_self(interpreter-eboot.bin mother3-vita-interpreter)
    mother3_create_vpk(mother3-vita-interpreter.vpk M3VT00003 interpreter-eboot.bin
        VERSION "02.02" NAME "Mother3 Vita Interpreter Test"
        FILE "${CMAKE_CURRENT_SOURCE_DIR}/CREDITS.md" "credits.md"
        FILE "${MOTHER3_ENGINE}/LICENSE" "licenses/gbarecomp.txt"
        FILE "${MOTHER3_ENGINE}/THIRD_PARTY_ATTRIBUTION.md" "licenses/attribution.md"
        FILE "${MOTHER3_ENGINE}/third_party/MPL-2.0.txt" "licenses/MPL-2.0.txt"
        FILE "${MOTHER3_ENGINE}/external/arm-recomp-core/LICENSE" "licenses/arm-recomp-core.txt")
endif()
if(MOTHER3_AOT_DIR)
    vita_create_self(private-eboot.bin mother3-vita)
    mother3_create_vpk(mother3-vita-private.vpk M3VT00002 private-eboot.bin
        VERSION "02.00" NAME "Mother3 Vita Private"
        FILE "${CMAKE_CURRENT_SOURCE_DIR}/CREDITS.md" "credits.md"
        FILE "${MOTHER3_ENGINE}/LICENSE" "licenses/gbarecomp.txt"
        FILE "${MOTHER3_ENGINE}/THIRD_PARTY_ATTRIBUTION.md" "licenses/attribution.md"
        FILE "${MOTHER3_ENGINE}/third_party/MPL-2.0.txt" "licenses/MPL-2.0.txt"
        FILE "${MOTHER3_ENGINE}/external/arm-recomp-core/LICENSE" "licenses/arm-recomp-core.txt")
endif()
