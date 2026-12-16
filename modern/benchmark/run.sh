#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
fixture="$PWD/private/gpsp-hybrid/fixture.gba"
if [[ ! -f "$fixture" || ! -x private/gpsp-hybrid/fixture ]]; then
    bash experiments/gpsp-hybrid/run.sh
fi
bash modern/generate.sh
gpsp="$PWD/audit-src/gpsp-hybrid"
old_engine="$PWD/audit-src/josiahg2502-glitch-Mother3Recomp/gbarecomp"
mkdir -p private/modern-hle/bench
c++ -std=c++20 -O2 -I"$gpsp" -I"$gpsp/libretro/libretro-common/include" -I"$old_engine/src/armv4t" \
    experiments/gpsp-hybrid/fixture.cpp private/gpsp-hybrid/generated/recompiled_*.cpp \
    private/gpsp-hybrid/generated/dispatch_table.cpp private/gpsp-hybrid/gpsp_bridge.o \
    "$gpsp/libgpsp-hybrid.a" -Wl,--wrap=execute_arm -lm -o private/modern-hle/bench/gpsp
private/modern-hle/bench/gpsp "$fixture" --reference

cmake -S modern/benchmark -B build-modern-bench-old -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DOLD_RUNTIME=ON
old_result=0
if cmake --build build-modern-bench-old --parallel 2; then
    build-modern-bench-old/fixture --rom "$fixture" --bios "${1:-$PWD/rom/gba_bios.bin}" \
        --bios-hle --bios-skip-intro --frames 10 || old_result=$?
else
    old_result=$?
fi

cmake -S modern/benchmark -B build-modern-bench-host -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DGBARECOMP_TOMLPP_INCLUDE_DIR="$PWD/audit-src/tomlplusplus"
cmake --build build-modern-bench-host --parallel 2
build-modern-bench-host/fixture --rom "$fixture" --bios "" --bios-skip-intro --frames 10
exit "$old_result"
