# Instrument the pinned core in the build directory so the desktop checkout
# keeps exactly the upstream CPU implementation and compile options.
set(dispatch_source "${MOTHER3_ENGINE}/src/armv4t/runtime_arm.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${dispatch_source}")
file(READ "${dispatch_source}" dispatch_text)
string(REPLACE "\r\n" "\n" dispatch_text "${dispatch_text}")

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

set(dispatch_output "${CMAKE_CURRENT_BINARY_DIR}/runtime_arm_vita.cpp")
file(CONFIGURE OUTPUT "${dispatch_output}" CONTENT
     "#include <cstdint>\nstd::uint64_t vita_static_ram_dispatches = 0;\nstd::uint64_t vita_static_table_dispatches = 0;\nstd::uint64_t vita_static_bios_dispatches = 0;\n@dispatch_text@"
     @ONLY)

get_target_property(dispatch_sources gbarecomp_armv4t SOURCES)
list(REMOVE_ITEM dispatch_sources src/armv4t/runtime_arm.cpp)
list(FILTER dispatch_sources EXCLUDE REGEX "/arm_codegen\\.cpp$")
set_property(TARGET gbarecomp_armv4t PROPERTY SOURCES "${dispatch_sources}")
target_sources(gbarecomp_armv4t PRIVATE "${dispatch_output}")
