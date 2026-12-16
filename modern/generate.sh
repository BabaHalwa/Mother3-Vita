#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
generator="$root/build-modern-host/gba_recompile"
input="$root/private/gpsp-hybrid/fixture.gba"
config="$root/private/gpsp-hybrid/fixture.toml"
out="$root/private/modern-hle/fixture"
mkdir -p "$out"
"$generator" --rom "$input" --config "$config" --out "$out" --max-functions 65536 \
    > "$out/generate.log" 2>&1 || { tail -40 "$out/generate.log"; exit 1; }
if grep -qiE '^[[:blank:]]*[{]0x[0-9a-f]*[13579bdf]u, 1u,' "$out/dispatch_table.cpp"; then
    echo "Unaligned Thumb dispatch address in modern corpus" >&2
    exit 1
fi
sha256sum "$input" | cut -d' ' -f1 > "$out/rom.sha256"
sha1sum "$input" | cut -d' ' -f1 > "$out/rom.sha1"
cp "$input" "$out/fixture.gba"
printf '%s\n' "$out"
