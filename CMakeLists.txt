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
option(MOTHER3_FAST_DEVICES "Use equivalent Vita event, memory and dispatch fast paths" ON)
option(MOTHER3_RASTER_WORKER "Render immutable software scanlines on a Vita worker" ON)
option(MOTHER3_TUNE_MUSIC "Use -O2 for the two measured music shards" ON)
include(cmake/VitaCpuProfile.cmake)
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
set(vita_perf_include "#include \"${CMAKE_CURRENT_SOURCE_DIR}/src/vita/performance.h\"\n#include \"${CMAKE_CURRENT_SOURCE_DIR}/src/vita/dispatch_slice.h\"\n")
get_target_property(gba_sources gbarecomp_gba SOURCES)
list(REMOVE_ITEM gba_sources src/gba/gba_bus.cpp src/gba/gba_ppu.cpp)
set(gpu_ppu_include "#include \"${CMAKE_CURRENT_SOURCE_DIR}/src/vita/gpu_ppu.h\"\n")
set(bus_source "${MOTHER3_ENGINE}/src/gba/gba_bus.cpp")
set(ppu_source "${MOTHER3_ENGINE}/src/gba/gba_ppu.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${bus_source}" "${ppu_source}")
file(READ "${bus_source}" bus_text)
string(REPLACE "void GbaBus::deserialize(gbarecomp::debug::SnapshotReader& r) {"
    "void GbaBus::deserialize(gbarecomp::debug::SnapshotReader& r) {\n    vita::gpu_ppu::wrote_video(7u);"
    bus_text "${bus_text}")
foreach(width IN ITEMS 1 2 4)
    set(anchor "if (write_observer_ && observe_write(region, off, addr, ${width}, v)) return;")
    if(width EQUAL 1)
        set(video_change "bytes[off] != v")
    elseif(width EQUAL 2)
        set(video_change "load_u16(bytes + off) != v")
    else()
        set(video_change "load_u32(bytes + off) != v")
    endif()
    string(REPLACE "${anchor}" "${anchor}
    if (region == Region::Vram || region == Region::Pal || region == Region::Oam) {
        const auto* bytes = region == Region::Vram ? vram_.data() :
                            region == Region::Pal ? pal_.data() : oam_.data();
        const auto size = region == Region::Vram ? vram_.size() :
                          region == Region::Pal ? pal_.size() : oam_.size();
        if (off <= size - ${width} && ${video_change})
            vita::gpu_ppu::wrote_video(region == Region::Vram ? 1u : region == Region::Pal ? 2u : 4u);
    }" bus_text "${bus_text}")
endforeach()
set(bus_output "${CMAKE_CURRENT_BINARY_DIR}/gba_bus_vita.cpp")
file(CONFIGURE OUTPUT "${bus_output}" CONTENT "@gpu_ppu_include@@bus_text@" @ONLY)
file(READ "${ppu_source}" ppu_text)
include(cmake/SoftwareRaster.cmake)
set(ppu_output "${CMAKE_CURRENT_BINARY_DIR}/gba_ppu_vita.cpp")
file(CONFIGURE OUTPUT "${ppu_output}" CONTENT
    "#include \"@CMAKE_CURRENT_SOURCE_DIR@/src/vita/raster_worker.h\"\n@ppu_text@" @ONLY)
if(GBARECOMP_SCANLINE_IMPLEMENTATION STREQUAL "HLE")
    set_source_files_properties("${ppu_output}" TARGET_DIRECTORY gbarecomp_gba
        PROPERTIES COMPILE_DEFINITIONS GBARECOMP_SCANLINE_HLE=1)
endif()
list(APPEND gba_sources "${bus_output}" "${ppu_output}")
foreach(source IN ITEMS src/gba/gba_io.cpp src/gba/gba_rtc.cpp src/gba/gba_wireless.cpp src/gba/gba_audio.cpp)
    list(REMOVE_ITEM gba_sources "${source}")
    set(path "${MOTHER3_ENGINE}/${source}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${path}")
    file(READ "${path}" gba_text)
    string(REPLACE "%zu" "%u" gba_text "${gba_text}")
    if(MOTHER3_FAST_DEVICES AND source STREQUAL "src/gba/gba_io.cpp")
        # The four hardware prescalers are powers of two. Preserve the
        # 64-bit accumulator so arbitrary catch-up deltas cannot overflow.
        string(REPLACE "void GbaIo::tick_timers(uint32_t cycles) {\n    static constexpr uint32_t kPrescale[4] = {1, 64, 256, 1024};"
            "void GbaIo::tick_timers(uint32_t cycles) {\n    static constexpr unsigned kShift[4] = {0, 6, 8, 10};"
            gba_text "${gba_text}")
        string(REPLACE "const uint32_t prescale = kPrescale[ctrl & 0x3u];"
            "const unsigned shift = kShift[ctrl & 0x3u];" gba_text "${gba_text}")
        string(REPLACE "ticks = accumulated / prescale;" "ticks = accumulated >> shift;" gba_text "${gba_text}")
        string(REPLACE "accumulated % prescale" "accumulated & ((1u << shift) - 1u)" gba_text "${gba_text}")
    endif()
    if(source STREQUAL "src/gba/gba_io.cpp")
        string(PREPEND gba_text "#include \"${CMAKE_CURRENT_SOURCE_DIR}/src/vita/cpu_profile.h\"\n")
        vita_profile_entry(gba_text "void GbaIo::tick_timers(uint32_t cycles) {" timers 128)
        vita_profile_entry(gba_text "void GbaIo::run_immediate_dma(int channel) {" dma 8)
        vita_profile_entry(gba_text "void GbaIo::run_timed_dma(int start_mode) {" dma 8)
        vita_profile_entry(gba_text "void GbaIo::run_sound_fifo_dma(int channel) {" dma 8)
    elseif(source STREQUAL "src/gba/gba_audio.cpp")
        string(PREPEND gba_text "#include \"${CMAKE_CURRENT_SOURCE_DIR}/src/vita/cpu_profile.h\"\n")
        vita_profile_entry(gba_text "void GbaAudio::tick(uint32_t cycles) {" gba_audio 128)
    endif()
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
string(PREPEND bridge_text "${gpu_ppu_include}")
string(REPLACE "ppu->mark_framebuffer_latched();"
    "{\n                vita::PhaseTimer latch_timer(vita::Phase::ppu);\n                ppu->mark_framebuffer_latched();\n                vita::gpu_ppu::latch();\n            }"
    bridge_text "${bridge_text}")
string(REPLACE "%zu" "%u" bridge_text "${bridge_text}")
if(MOTHER3_FAST_DEVICES)
    string(PREPEND bridge_text "#include \"${CMAKE_CURRENT_SOURCE_DIR}/src/vita/device_fast.h\"\n")
    foreach(bits IN ITEMS 8 16 32)
        math(EXPR bytes "${bits} / 8")
        set(read_entry "extern \"C\" uint${bits}_t bus_read_u${bits}(uint32_t addr) {")
        string(REPLACE "${read_entry}" "${read_entry}
    uint${bits}_t ram_value;
    if (vita::read_work_ram(gbarecomp::g_active_bus, addr, ram_value)) {
        gbarecomp::sync_bios_access();
        return static_cast<uint${bits}_t>(apply_bus_read_override(addr, ${bytes}u, ram_value));
    }" bridge_text "${bridge_text}")
    endforeach()
    string(REPLACE "if (bus->io().irq_pending() && (g_cpu.cpsr & CPSR_I_BIT) == 0) {"
        "if ((g_cpu.cpsr & CPSR_I_BIT) == 0 && vita::irq_pending(bus->io().raw())) {"
        bridge_text "${bridge_text}")
    string(REPLACE [=[auto* bus = gbarecomp::g_active_bus;
    return bus ? bus->access_cycles(addr, static_cast<uint8_t>(width),
                                    sequential != 0u)
               : 1u;]=] [=[if (!gbarecomp::g_active_bus) return 1u;
    const uint32_t region = addr >> 24;
    if (region > 15u) return 1u;
    const auto& waits = g_runtime_waits;
    if (region >= 14u) return 1u + waits.n16[region];
    if (static_cast<uint8_t>(width) == 4u) return 1u + (sequential ? waits.s32[region] : waits.n32[region]);
    return 1u + (sequential ? waits.s16[region] : waits.n16[region]);]=]
        bridge_text "${bridge_text}")
    string(REPLACE "static void tick_devices(gba::GbaBus* bus, gba::GbaPpu* ppu, uint32_t cycles) {"
        "static void tick_devices(gba::GbaBus* bus, gba::GbaPpu* ppu, uint32_t cycles, bool single_chunk = false) {"
        bridge_text "${bridge_text}")
    string(REPLACE "uint32_t until_sample = bus->audio().cycles_until_next_sample();"
        "if (!single_chunk) {\n            uint32_t until_sample = bus->audio().cycles_until_next_sample();"
        bridge_text "${bridge_text}")
    string(REPLACE "if (chunk == 0) chunk = 1;" "if (chunk == 0) chunk = 1;\n        }"
        bridge_text "${bridge_text}")
    string(REPLACE "if (g_event_budget <= 0) {\n        tick_devices(bus, ppu, static_cast<uint32_t>(g_pending_cycles));"
        "if (g_event_budget <= 0) {\n        tick_devices(bus, ppu, static_cast<uint32_t>(g_pending_cycles), g_event_budget == 0);"
        bridge_text "${bridge_text}")
endif()
string(REPLACE "extern \"C\" bool runtime_should_yield(void) {"
    "extern \"C\" bool runtime_should_yield(void) {\n    if (vita::dispatch_stack_yield()) return true;"
    bridge_text "${bridge_text}")
vita_profile_entry(bridge_text "extern \"C\" bool runtime_should_yield(void) {" yield_check 1024 "g_cpu.R[15]")
vita_profile_entry(bridge_text "extern \"C\" void runtime_tick(uint32_t cycles) {" cycles 512)
vita_profile_entry(bridge_text "static inline void recompute_event_budget(gba::GbaBus* bus, gba::GbaPpu* ppu) {" schedule 128)
vita_profile_entry(bridge_text "extern \"C\" void runtime_idle_backedge(uint32_t header_pc) {" idle 256)
foreach(bits IN ITEMS 8 16 32)
    vita_profile_entry(bridge_text "extern \"C\" uint${bits}_t bus_read_u${bits}(uint32_t addr) {" bus_read 512)
    vita_profile_entry(bridge_text "extern \"C\" void bus_write_u${bits}(uint32_t addr, uint${bits}_t val) {" bus_write 256)
endforeach()
vita_profile_entry(bridge_text "uint32_t sequential) {\n" waitstates 512)
string(REPLACE "g_frame_present_quit) return true;" "g_frame_present_quit) return vita::suspend_slice();"
    bridge_text "${bridge_text}")
set(vblank_start "    if (yield_on_vblank &&")
set(vblank_end "    static const bool wd_on =")
string(FIND "${bridge_text}" "${vblank_start}" vblank_first)
string(FIND "${bridge_text}" "${vblank_end}" vblank_last)
if(vblank_first LESS 0 OR vblank_last LESS vblank_first)
    message(FATAL_ERROR "Missing pinned VBlank yield block.")
endif()
math(EXPR vblank_length "${vblank_last} - ${vblank_first}")
string(SUBSTRING "${bridge_text}" ${vblank_first} ${vblank_length} vblank_block)
string(REPLACE "return true;" "return vita::suspend_slice();" vblank_vita "${vblank_block}")
string(REPLACE "${vblank_block}" "${vblank_vita}" bridge_text "${bridge_text}")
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
set_property(SOURCE "${bridge_output}" TARGET_DIRECTORY gbarecomp_runtime
    APPEND PROPERTY COMPILE_OPTIONS -mtune=cortex-a9)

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
string(REPLACE "runtime_dispatch(g_cpu.R[15]);" "vita::dispatch_slice(g_cpu.R[15]);"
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
set(MOTHER3_VITA2D "${CMAKE_CURRENT_SOURCE_DIR}/audit-src/libvita2d" CACHE PATH "Pinned vita2d checkout")
require_revision("${MOTHER3_VITA2D}" a8f15ab09d5233f0a4e4ad0e8f6ade0da888cbed)
set(vita2d_library "${MOTHER3_VITA2D}/libvita2d/libvita2d.a")
if(NOT EXISTS "${vita2d_library}")
    message(FATAL_ERROR "Build the pinned vita2d archive before configuring.")
endif()
set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/src/vita/host_window.cpp"
    TARGET_DIRECTORY gbarecomp_runtime APPEND PROPERTY INCLUDE_DIRECTORIES
    "${MOTHER3_VITA2D}/libvita2d/include")
add_library(vita_gpu_ppu STATIC src/vita/gpu_ppu.cpp src/vita/raster_worker.cpp)
target_compile_options(vita_gpu_ppu PRIVATE -mtune=cortex-a9)
target_compile_definitions(vita_gpu_ppu PRIVATE MOTHER3_RASTER_WORKER=$<BOOL:${MOTHER3_RASTER_WORKER}>)
target_include_directories(vita_gpu_ppu PRIVATE "${MOTHER3_VITA2D}/libvita2d/include" "${MOTHER3_ENGINE}/src/gba")
target_link_libraries(vita_platform INTERFACE
    vita_gpu_ppu "${vita2d_library}" SceGxm_stub SceSysmodule_stub SceAppMgr_stub SceCommonDialog_stub
    SceAudio_stub SceCtrl_stub SceDisplay_stub SceIofilemgr_stub SceKernelThreadMgr_stub
    SceLibKernel_stub SceSysmem_stub pthread)
target_include_directories(vita_platform INTERFACE "${MOTHER3_ENGINE}/src/runtime")

# Compile the same platform frontend for the diagnostic eboot and for the
# cartridge runner. The diagnostic package has no firmware or cartridge data.
add_executable(mother3-vita-diagnostic
    src/vita/diagnostic_main.cpp src/vita/host_window.cpp src/vita/audio_output.cpp
    "${MOTHER3_ENGINE}/src/runtime/host_platform.cpp")
target_link_libraries(mother3-vita-diagnostic PRIVATE vita_platform)
target_include_directories(mother3-vita-diagnostic PRIVATE "${MOTHER3_VITA2D}/libvita2d/include")
vita_create_self(diagnostic-eboot.bin mother3-vita-diagnostic)
mother3_create_vpk(mother3-vita-diagnostic.vpk M3VT00001 diagnostic-eboot.bin
    VERSION "02.00" NAME "Mother3 Vita Diagnostics"
    FILE "${CMAKE_CURRENT_SOURCE_DIR}/CREDITS.md" "credits.md"
    FILE "${MOTHER3_VITA2D}/LICENSE" "licenses/vita2d.txt"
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
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${MOTHER3_AOT_DIR}/dispatch_table.cpp")
    file(STRINGS "${MOTHER3_AOT_DIR}/dispatch_table.cpp" odd_thumb_entry LIMIT_COUNT 1
        REGEX "^[ \t]*[{]0x[0-9A-Fa-f]*[13579BbDdFf]u, 1u,")
    if(odd_thumb_entry)
        message(FATAL_ERROR "Private cartridge corpus has unaligned Thumb PCs. Regenerate with the corrected profile.")
    endif()
    set(aot_sources ${aot_shards} "${MOTHER3_AOT_DIR}/dispatch_table.cpp")
    foreach(optional symbol_map data_symbol_map)
        if(EXISTS "${MOTHER3_AOT_DIR}/${optional}.cpp")
            list(APPEND aot_sources "${MOTHER3_AOT_DIR}/${optional}.cpp")
        endif()
    endforeach()
    set_source_files_properties(${aot_shards} PROPERTIES
        COMPILE_OPTIONS "-O1;-g0;-fno-exceptions;-fno-rtti;-fno-strict-aliasing")
    if(MOTHER3_TUNE_MUSIC)
        # These v1.3a shards contain the observed MPlayMain and MP2K command
        # paths. The ARM assembly comparison favored O2 over O1 and O3.
        foreach(shard IN ITEMS recompiled_018.cpp recompiled_046.cpp)
            set(music_source "${MOTHER3_AOT_DIR}/${shard}")
            if(music_source IN_LIST aot_shards)
                set_source_files_properties("${music_source}" PROPERTIES
                    COMPILE_OPTIONS "-O2;-g0;-fno-exceptions;-fno-rtti;-fno-strict-aliasing")
            endif()
        endforeach()
    endif()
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
        FILE "${MOTHER3_VITA2D}/LICENSE" "licenses/vita2d.txt"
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
        FILE "${MOTHER3_VITA2D}/LICENSE" "licenses/vita2d.txt"
        FILE "${MOTHER3_ENGINE}/LICENSE" "licenses/gbarecomp.txt"
        FILE "${MOTHER3_ENGINE}/THIRD_PARTY_ATTRIBUTION.md" "licenses/attribution.md"
        FILE "${MOTHER3_ENGINE}/third_party/MPL-2.0.txt" "licenses/MPL-2.0.txt"
        FILE "${MOTHER3_ENGINE}/external/arm-recomp-core/LICENSE" "licenses/arm-recomp-core.txt")
endif()
