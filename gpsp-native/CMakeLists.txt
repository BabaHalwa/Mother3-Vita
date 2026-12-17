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
set(vita2d "${CMAKE_CURRENT_SOURCE_DIR}/../audit-src/libvita2d/libvita2d")
set(vita "${CMAKE_CURRENT_SOURCE_DIR}/../src/vita")
find_package(ZLIB REQUIRED)
add_executable(mother3-gpsp main.cpp audio_output.cpp quick_menu.cpp persistence.cpp)
target_include_directories(mother3-gpsp PRIVATE "${vita}" "${vita2d}/include"
    "${core}/libretro/libretro-common/include")
target_compile_options(mother3-gpsp PRIVATE -Wall -Wextra -O2 -mcpu=cortex-a9)
target_link_options(mother3-gpsp PRIVATE -Wl,--wrap=execute_arm_translate -Wl,--wrap=sceKernelOpenVMDomain -Wl,--wrap=sceKernelSyncVMDomain)
target_link_libraries(mother3-gpsp PRIVATE "${core}/gpsp_libretro_vita.a" "${vita2d}/libvita2d.a"
    ZLIB::ZLIB SceAudio_stub SceCtrl_stub SceDisplay_stub SceGxm_stub SceIofilemgr_stub
    SceKernelThreadMgr_stub SceLibKernel_stub ScePower_stub SceSysmem_stub SceSysmodule_stub
    SceAppMgr_stub SceCommonDialog_stub ScePgf_stub m)
vita_create_self(gpsp-eboot.bin mother3-gpsp UNSAFE)
if(GPSP_WIDESCREEN)
    target_sources(mother3-gpsp PRIVATE widescreen.cpp)
    target_compile_definitions(mother3-gpsp PRIVATE GPSP_WIDESCREEN)
    set(package mother3-gpsp-wide.vpk)
    set(title M3VT00007)
    set(display_name "Mother 3")
    set(app_version "01.10")
else()
    set(package mother3-gpsp.vpk)
    set(title M3VT00006)
    set(display_name "Mother 3 (gpSP)")
    set(app_version "01.02")
endif()
set(livearea_files)
if(GPSP_WIDESCREEN AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../sce_sys/livearea/contents/template.xml")
    foreach(asset icon0.png pic0.png livearea/contents/bg0.png livearea/contents/startup.png livearea/contents/template.xml)
        list(APPEND livearea_files FILE "${CMAKE_CURRENT_SOURCE_DIR}/../sce_sys/${asset}" "sce_sys/${asset}")
    endforeach()
endif()
vita_create_vpk(${package} ${title} gpsp-eboot.bin VERSION "${app_version}" NAME "${display_name}"
    ${livearea_files}
    FILE "${core}/COPYING" "licenses/GPL-2.0.txt"
    FILE "${vita2d}/../LICENSE" "licenses/vita2d.txt"
    FILE "${CMAKE_CURRENT_SOURCE_DIR}/README.md" "README.md")
