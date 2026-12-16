# Instrument the pinned core in the build directory so the desktop checkout
# keeps exactly the upstream CPU implementation and compile options.
set(dispatch_source "${MOTHER3_ENGINE}/src/armv4t/runtime_arm.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${dispatch_source}")
file(READ "${dispatch_source}" dispatch_text)
string(REPLACE "\r\n" "\n" dispatch_text "${dispatch_text}")
string(REPLACE "bool g_return_yield = false, g_dispatch_suspended = false;"
    "bool g_return_yield = false;\nusing vita::g_dispatch_suspended;"
    dispatch_text "${dispatch_text}")
string(PREPEND dispatch_text "#include \"${CMAKE_CURRENT_SOURCE_DIR}/src/vita/cpu_profile.h\"\n")
vita_profile_entry(dispatch_text [=[const DispatchEntry* dispatch_resolve(uint32_t target_pc) {]=] dispatch 128)
vita_profile_entry(dispatch_text [=[extern "C" void runtime_irq(uint32_t return_address) {]=] irq 8)

function(add_dispatch_counter needle counter)
    string(FIND "${dispatch_text}" "${needle}" offset)
    if(offset EQUAL -1)
        message(FATAL_ERROR "The pinned dispatch source changed at the ${counter} counter site.")
    endif()
    string(REPLACE "${needle}" "++${counter};\n        ${needle}"
        dispatch_text "${dispatch_text}")
    set(dispatch_text "${dispatch_text}" PARENT_SCOPE)
endfunction()

add_dispatch_counter("return &ram_entry;" vita_static_ram_dispatches)
add_dispatch_counter("g_runtime_resume_pc = entry->resume ? pc : 0u;"
    "(pc < kBiosRegionEnd ? vita_static_bios_dispatches : vita_static_table_dispatches)")

# Immutable cartridge entries are safe to cache after the existing guarded
# address and verified RAM-template checks. The overlay/bridge path is intact.
if(MOTHER3_FAST_DEVICES)
    set(cart_lookup "entry = lookup_in(kDispatchTable, kDispatchTableLen, pc, thumb);")
    string(REPLACE "${cart_lookup}" [=[const uint32_t key = pc | uint32_t(thumb);
        struct CachedDispatch { uint32_t key; const DispatchEntry* entry; };
        static CachedDispatch cache[1024]{};
        auto& slot = cache[((pc >> 1) ^ (pc >> 12) ^ uint32_t(thumb)) & 1023u];
        if (slot.entry && slot.key == key) {
            entry = slot.entry;
        } else {
            entry = lookup_in(kDispatchTable, kDispatchTableLen, pc, thumb);
            if (entry) slot = {key, entry};
        }]=] dispatch_text "${dispatch_text}")
endif()

# A synchronous IRQ has its own shallow redispatch loop.
string(REPLACE "runtime_dispatch(g_cpu.R[15]);" "vita::dispatch_slice(g_cpu.R[15]);"
    dispatch_text "${dispatch_text}")
string(REPLACE "g_call_return_floor    = g_call_return_depth;"
    "const uint32_t saved_hostless = g_call_return_hostless;\n    g_call_return_floor    = g_call_return_depth;"
    dispatch_text "${dispatch_text}")
string(REPLACE "g_call_return_floor = saved_floor;\n    --g_irq_nest_depth;"
    "g_call_return_floor = saved_floor;\n    g_call_return_hostless = saved_hostless;\n    clamp_call_return_hostless();\n    --g_irq_nest_depth;"
    dispatch_text "${dispatch_text}")
set(dispatch_output "${CMAKE_CURRENT_BINARY_DIR}/runtime_arm_vita.cpp")
file(CONFIGURE OUTPUT "${dispatch_output}" CONTENT
     "#include \"@CMAKE_CURRENT_SOURCE_DIR@/src/vita/dispatch_slice.h\"\nstd::uint64_t vita_static_ram_dispatches = 0;\nstd::uint64_t vita_static_table_dispatches = 0;\nstd::uint64_t vita_static_bios_dispatches = 0;\n@dispatch_text@\n#include \"@CMAKE_CURRENT_SOURCE_DIR@/src/vita/dispatch_slice.inc\"\n"
     @ONLY)

get_target_property(dispatch_sources gbarecomp_armv4t SOURCES)
list(REMOVE_ITEM dispatch_sources src/armv4t/runtime_arm.cpp)
list(FILTER dispatch_sources EXCLUDE REGEX "/arm_codegen\\.cpp$")
set_property(TARGET gbarecomp_armv4t PROPERTY SOURCES "${dispatch_sources}")
target_sources(gbarecomp_armv4t PRIVATE "${dispatch_output}")
