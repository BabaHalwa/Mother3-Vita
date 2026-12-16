#!/usr/bin/env bash
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
here="$root/experiments/gpsp-hybrid"
gpsp="$root/audit-src/gpsp-hybrid"
engine="$root/audit-src/josiahg2502-glitch-Mother3Recomp/gbarecomp"
generator="$root/audit-src/desktop-reference/gbarecomp_build/gba_recompile"
out="$root/private/gpsp-hybrid"
mkdir -p "$out/generated"

test "$(git -C "$gpsp" rev-parse HEAD)" = 6d362f608b1ea758062c8a0720f921946229ecf6
make -s -C "$gpsp" -j2 platform=unix HAVE_DYNAREC=0 STATIC_LINKING=1 TARGET=libgpsp-hybrid.a

python3 - "$out" <<'PY'
from hashlib import md5, sha1
from pathlib import Path
from struct import pack_into
import sys

out = Path(sys.argv[1])
rom = bytearray(32768)
pack_into("<I", rom, 0, 0xEA00002E) # b 0x080000c0
rom[0xA0:0xAC] = b"HYBRID TEST "
rom[0xAC:0xB0] = b"HYBR"
rom[0xB2] = 0x96
rom[0xBD] = (-0x19 - sum(rom[0xA0:0xBD])) & 255
# mov r0,#0x02000000; ldr r1,[r0]; add r1,r1,#1; str r1,[r0]; b loop
pack_into("<5I", rom, 0xC0, 0xE3A00402, 0xE5901000, 0xE2811001, 0xE5801000, 0xEAFFFFFB)
(out / "fixture.gba").write_bytes(rom)
(out / "fixture.toml").write_text(f"""
[program]
name = "Synthetic hybrid fixture"
id = "HYBR"
load_address = 0x08000000
size = {len(rom)}
entry_pc = 0x08000000
static_resume_all = true
speculative_literal_harvest = false
aot_scan_start = 0x08000000
aot_scan_end = 0x080000D4
codegen_shards = 2

[identity]
sha1 = "{sha1(rom).hexdigest()}"
md5 = "{md5(rom).hexdigest()}"

[[data_range]]
start = 0x08000004
end = 0x080000C0
""")
PY

"$generator" --rom "$out/fixture.gba" --config "$out/fixture.toml" \
    --out "$out/generated" --max-functions 32 > "$out/generator.log" 2>&1 || {
    tail -30 "$out/generator.log"
    exit 1
}

inc=(-I"$gpsp" -I"$gpsp/libretro/libretro-common/include")
cc -O2 -DINLINE=inline "${inc[@]}" -c "$here/gpsp_bridge.c" -o "$out/gpsp_bridge.o"
c++ -std=c++20 -O2 "${inc[@]}" -I"$engine/src/armv4t" \
    "$here/fixture.cpp" "$out"/generated/recompiled_*.cpp "$out/generated/dispatch_table.cpp" \
    "$out/gpsp_bridge.o" "$gpsp/libgpsp-hybrid.a" -Wl,--wrap=execute_arm -lm -o "$out/fixture"
"$out/fixture" "$out/fixture.gba"
"$out/fixture" "$out/fixture.gba" --reference

if [[ ${1:-} == --vita-link ]]; then
    : "${VITASDK:?Set VITASDK to the VitaSDK installation}"
    export PATH="$VITASDK/bin:$PATH"
    vita_src="$out/vita-gpsp"
    if [[ ! -f "$vita_src/Makefile" ]]; then
        mkdir -p "$vita_src"
        git -C "$gpsp" archive HEAD | tar -x -C "$vita_src"
    fi
    make -s -C "$vita_src" -j2 platform=vita HAVE_DYNAREC=0 OVERCLOCK_60FPS=0 \
        'OPTIMIZE=-O2 -DNDEBUG -fno-fast-math'
    abi=(-marm -mcpu=cortex-a9 -mfloat-abi=hard)
    vita_inc=(-I"$vita_src" -I"$vita_src/libretro/libretro-common/include")
    arm-vita-eabi-gcc -O2 -DINLINE=inline "${abi[@]}" "${vita_inc[@]}" \
        -c "$here/gpsp_bridge.c" -o "$out/gpsp_bridge.vita.o"
    arm-vita-eabi-g++ -std=c++20 -O2 "${abi[@]}" "${vita_inc[@]}" -I"$engine/src/armv4t" \
        "$here/fixture.cpp" "$out"/generated/recompiled_*.cpp "$out/generated/dispatch_table.cpp" \
        "$out/gpsp_bridge.vita.o" "$vita_src/gpsp_libretro_vita.a" -Wl,--wrap=execute_arm \
        -Wl,-q -lm -o "$out/fixture-vita.elf"
fi
