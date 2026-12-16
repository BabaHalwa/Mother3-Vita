cmake_minimum_required(VERSION 3.20)
project(ModernHleBenchmark LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(GBARECOMP_EMBEDDED ON CACHE BOOL "" FORCE)
get_filename_component(repo "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
if(OLD_RUNTIME)
    set(engine "${repo}/audit-src/josiahg2502-glitch-Mother3Recomp/gbarecomp")
    set(corpus "${repo}/private/gpsp-hybrid/generated")
    set(libs "${repo}/audit-src/desktop-reference/gbarecomp_build")
    file(GLOB generated CONFIGURE_DEPENDS "${corpus}/*.cpp")
    add_executable(fixture main.cpp ${generated})
    target_compile_definitions(fixture PRIVATE OLD_RUNTIME)
    find_package(SDL2 REQUIRED)
    target_link_libraries(fixture PRIVATE -Wl,--start-group
        "${libs}/libgbarecomp_runtime.a" "${libs}/libgbarecomp_gba.a"
        "${libs}/libgbarecomp_armv4t.a" "${libs}/libgbarecomp_debug.a"
        "${libs}/libgbarecomp_recompile_core.a" "${libs}/libgbarecomp_heal_gate.a"
        "${libs}/../libgame_launcher_ui.a"
        -Wl,--end-group SDL2::SDL2 dl pthread z)
else()
    set(engine "${repo}/audit-src/mstan-hybrid")
    set(GBARECOMP_VITA_SOFTWARE_BENCHMARK ON)
    add_subdirectory("${engine}" engine EXCLUDE_FROM_ALL)
    include("${engine}/cmake/GbaRuntimeTargets.cmake")
    gbarecomp_collect_generated_sources(generated DIRECTORY "${repo}/private/modern-hle/fixture")
    add_executable(fixture main.cpp ${generated})
    target_link_gbarecomp_runtime_stack(fixture)
endif()
target_include_directories(fixture PRIVATE "${engine}/src/runtime"
    "${engine}/src/armv4t" "${engine}/src/gba")
