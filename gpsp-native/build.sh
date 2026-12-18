#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail
cd "$(dirname "$0")/.."
: "${VITASDK:=/home/halwa/vitasdk}"
export VITASDK PATH="$VITASDK/bin:$PATH"
if [[ -d release-assets ]]; then
    : "${GPSP_PRIVATE_MEDIA_DIR:=$PWD/release-assets/media}"
    : "${GPSP_PRIVATE_LIVEAREA_DIR:=$PWD/release-assets/sce_sys}"
    : "${GPSP_SHADER_DIR:=$PWD/release-assets/shaders}"
fi
revision=6d362f608b1ea758062c8a0720f921946229ecf6
upstream="$PWD/audit-src/gpsp-hybrid"
source="$PWD/build-gpsp-native/core"
build=build-gpsp-native
wide=OFF
wide_patch=gpsp-native/prepare_wide_core.py
if [[ ${1:-} == --wide || ${1:-} == --wide-core-only ]]; then
    build=build-gpsp-wide
    source="$PWD/$build/core"
    wide=ON
fi
if [[ ! -f "$upstream/Makefile" ]]; then
    git clone https://github.com/libretro/gpsp.git "$upstream"
    git -C "$upstream" checkout --detach "$revision"
fi
if [[ ! -f "$source/.prepared" || gpsp-native/prepare_core.py -nt "$source/.prepared" ||
      ( $wide == ON && $wide_patch -nt "$source/.prepared" ) ]]; then
    mkdir -p "$source"
    if [[ -e "$upstream/.git" ]]; then
        git -C "$upstream" archive "$revision" | tar -x -C "$source"
    else
        test "$(cat "$upstream/REVISION")" = "$revision"
        cp -a "$upstream/." "$source/"
    fi
    python3 gpsp-native/prepare_core.py "$source"
    if [[ $wide == ON ]]; then python3 "$wide_patch" "$source"; fi
    touch "$source/.prepared"
fi
make -C "$source" -j2 platform=vita HAVE_DYNAREC=1 OVERCLOCK_60FPS=0 GIT_VERSION=\"${revision:0:7}\"
if [[ ${1:-} == --core-only || ${1:-} == --wide-core-only ]]; then exit 0; fi
if [[ ! -f audit-src/libvita2d/libvita2d/libvita2d.a ]]; then
    make -C audit-src/libvita2d/libvita2d -j2
fi
cmake -S gpsp-native -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
    -DGPSP_CORE_DIR="$source" -DGPSP_WIDESCREEN="$wide" \
    -DGPSP_PRIVATE_MEDIA_DIR="${GPSP_PRIVATE_MEDIA_DIR:-}" \
    -DGPSP_PRIVATE_LIVEAREA_DIR="${GPSP_PRIVATE_LIVEAREA_DIR:-}" \
    -DGPSP_SHADER_DIR="${GPSP_SHADER_DIR:-}"
cmake --build "$build" --parallel 2
