# SPDX-License-Identifier: GPL-2.0-only
cmake_minimum_required(VERSION 3.20)
project(Mother3GpspVita LANGUAGES C CXX)
if(NOT VITA)
    message(FATAL_ERROR "Use the VitaSDK toolchain via gpsp-native/build.sh")
endif()
set(CMAKE_CXX_STANDARD 17)
include("$ENV{VITASDK}/share/vita.cmake")
set(GPSP_CORE_DIR "${CMAKE_BINARY_DIR}/core" CACHE PATH "Prepared gpSP build directory")
set(core "${GPSP_CORE_DIR}")
option(GPSP_WIDESCREEN "Build the separate experimental widescreen app" OFF)
set(GPSP_PRIVATE_MEDIA_DIR "" CACHE PATH "Optional prepared private intro and audio directory")
set(GPSP_PRIVATE_LIVEAREA_DIR "" CACHE PATH "Optional private sce_sys artwork directory")
set(GPSP_SHADER_DIR "" CACHE PATH "Directory of offline-compiled display shaders")
set(vita2d "${CMAKE_CURRENT_SOURCE_DIR}/../audit-src/libvita2d/libvita2d")
set(vita "${CMAKE_CURRENT_SOURCE_DIR}/../src/vita")
find_package(ZLIB REQUIRED)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    rom_manifest.json generate_rom_manifest.py locales/catalog.json locales/generate.py)
execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/generate_rom_manifest.py" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/locales/generate.py" COMMAND_ERROR_IS_FATAL ANY)
set(safe_vita2d "${CMAKE_BINARY_DIR}/vita2d-safe")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/prepare_vita2d.py")
execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/prepare_vita2d.py"
    "${vita2d}/source" "${safe_vita2d}" COMMAND_ERROR_IS_FATAL ANY)
add_executable(mother3-gpsp main.cpp localization.cpp rom_variants.cpp third_party/sha256/sha256.c audio_output.cpp quick_menu.cpp persistence.cpp media.cpp touch_input.cpp)
if(GPSP_WIDESCREEN)
    target_sources(mother3-gpsp PRIVATE "${safe_vita2d}/vita2d_draw_safe.c" "${safe_vita2d}/vita2d_texture_safe.c")
    set_source_files_properties(quick_menu.cpp shader_vita2d.c "${safe_vita2d}/vita2d_draw_safe.c"
        "${safe_vita2d}/vita2d_texture_safe.c" PROPERTIES COMPILE_OPTIONS "-g1")
endif()
target_include_directories(mother3-gpsp PRIVATE "${vita}" "${vita2d}/include" "${vita2d}/source" "${safe_vita2d}"
    "${core}/libretro/libretro-common/include")
target_compile_options(mother3-gpsp PRIVATE -Wall -Wextra -O2 -mcpu=cortex-a9)
target_link_options(mother3-gpsp PRIVATE -Wl,--wrap=execute_arm_translate -Wl,--wrap=sceKernelOpenVMDomain -Wl,--wrap=sceKernelSyncVMDomain)
target_link_options(mother3-gpsp PRIVATE "-Wl,-T,${CMAKE_CURRENT_SOURCE_DIR}/sce_metadata.ld")
target_link_libraries(mother3-gpsp PRIVATE "${core}/gpsp_libretro_vita.a" "${vita2d}/libvita2d.a"
    ZLIB::ZLIB SceAudio_stub SceCtrl_stub SceDisplay_stub SceGxm_stub SceIofilemgr_stub
    SceKernelThreadMgr_stub SceLibKernel_stub ScePower_stub SceSysmem_stub SceSysmodule_stub
    SceAppMgr_stub SceCommonDialog_stub SceAvPlayer_stub_weak SceTouch_stub m)
vita_create_self(gpsp-eboot.bin mother3-gpsp UNSAFE)
if(GPSP_WIDESCREEN)
    target_sources(mother3-gpsp PRIVATE widescreen.cpp shader_vita2d.c)
    target_include_directories(mother3-gpsp PRIVATE "${vita2d}/source")
    target_compile_definitions(mother3-gpsp PRIVATE GPSP_WIDESCREEN)
    set(package mother3-gpsp-wide.vpk)
    set(title M3VT00007)
    set(display_name "Mother 3")
    set(app_version "02.30")
else()
    set(package mother3-gpsp.vpk)
    set(title M3VT00006)
    set(display_name "Mother 3 (gpSP)")
    set(app_version "01.02")
endif()
set(shader_files)
if(GPSP_WIDESCREEN AND GPSP_SHADER_DIR)
    foreach(shader RANGE 0 4)
        list(APPEND shader_files FILE "${GPSP_SHADER_DIR}/${shader}.gxp" "shaders/${shader}.gxp")
    endforeach()
endif()
set(livearea_files)
if(GPSP_WIDESCREEN AND GPSP_PRIVATE_LIVEAREA_DIR)
    foreach(asset icon0.png pic0.png livearea/contents/bg0.png livearea/contents/startup.png livearea/contents/template.xml)
        list(APPEND livearea_files FILE "${GPSP_PRIVATE_LIVEAREA_DIR}/${asset}" "sce_sys/${asset}")
    endforeach()
endif()
set(media_files)
set(credits "${CMAKE_CURRENT_SOURCE_DIR}/../CREDITS.md")
if(GPSP_PRIVATE_MEDIA_DIR)
    foreach(asset startup.mp4 menutheme.pcm yes.pcm no.pcm pause.pcm confirm.pcm)
        if(EXISTS "${GPSP_PRIVATE_MEDIA_DIR}/${asset}")
            list(APPEND media_files FILE "${GPSP_PRIVATE_MEDIA_DIR}/${asset}" "media/${asset}")
        endif()
    endforeach()
endif()
vita_create_vpk(${package} ${title} gpsp-eboot.bin VERSION "${app_version}" NAME "${display_name}"
    ${livearea_files}
    ${media_files}
    ${shader_files}
    FILE "${credits}" "CREDITS.md"
    FILE "${core}/COPYING" "licenses/GPL-2.0.txt"
    FILE "${vita2d}/../LICENSE" "licenses/vita2d.txt"
    FILE "${CMAKE_CURRENT_SOURCE_DIR}/licenses/zlib.txt" "licenses/zlib.txt"
    FILE "${CMAKE_CURRENT_SOURCE_DIR}/licenses/shaders.txt" "licenses/shaders.txt"
    FILE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/sha256/README.md" "licenses/sha256.txt"
    FILE "${CMAKE_CURRENT_SOURCE_DIR}/fonts/strawberry.bin" "fonts/strawberry.bin"
    FILE "${CMAKE_CURRENT_SOURCE_DIR}/fonts/unicode.bin" "fonts/unicode.bin"
    FILE "${CMAKE_CURRENT_SOURCE_DIR}/fonts/notice.bin" "fonts/notice.bin"
    FILE "${CMAKE_CURRENT_SOURCE_DIR}/fonts/dejavu-LICENSE.txt" "licenses/dejavu.txt"
    FILE "${CMAKE_CURRENT_SOURCE_DIR}/fonts/fredoka-OFL.txt" "licenses/fredoka-OFL.txt"
    FILE "${CMAKE_CURRENT_SOURCE_DIR}/fonts/pixelifysans-OFL.txt" "licenses/pixelifysans-OFL.txt"
    FILE "${CMAKE_CURRENT_SOURCE_DIR}/../README.md" "README.md")
