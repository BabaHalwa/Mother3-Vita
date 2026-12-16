#!/usr/bin/env bash
set -euo pipefail

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
export VITASDK="${VITASDK:-/usr/local/vitasdk}"
export PATH="$VITASDK/bin:$PATH"
build="${MOTHER3_BUILD_DIR:-$root/build-vita}"
cmake -S "$root" -B "$build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" "$@"
targets=(mother3-vita-diagnostic.vpk mother3-vita)
if grep -q '^MOTHER3_AOT_DIR:PATH=.' "$build/CMakeCache.txt"; then
    targets+=(mother3-vita-private.vpk)
fi
if ! cmake --build "$build" --target "${targets[@]}" --parallel "${JOBS:-6}" -- -k 0 > "$build/build.log" 2>&1; then
    grep -E 'FAILED:|error:|undefined reference|Error:' "$build/build.log" || tail -30 "$build/build.log"
    exit 1
fi
vita-elf-create "$build/mother3-vita" "$build/mother3-vita-linkcheck.velf"
printf 'Build complete: %s\n' "$build"
