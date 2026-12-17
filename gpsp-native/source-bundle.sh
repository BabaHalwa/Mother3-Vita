#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail
cd "$(dirname "$0")/.."
repo=$PWD
out=$(realpath -m "${1:-$repo/build-gpsp-native}")
mkdir -p "$out"
revision=6d362f608b1ea758062c8a0720f921946229ecf6
vita2d_revision=a8f15ab09d5233f0a4e4ad0e8f6ade0da888cbed
staging=$(mktemp -d "$out/source.XXXXXXXX")
mkdir -p "$staging/audit-src/gpsp-hybrid" "$staging/audit-src/libvita2d" "$staging/src/vita"
git -C audit-src/gpsp-hybrid archive "$revision" | tar -x -C "$staging/audit-src/gpsp-hybrid" \
    --exclude=bios/open_gba_bios.bin
printf '%s\n' "$revision" > "$staging/audit-src/gpsp-hybrid/REVISION"
git -C audit-src/libvita2d archive "$vita2d_revision" | tar -x -C "$staging/audit-src/libvita2d" --exclude=sample
cp -a gpsp-native "$staging/"
cp COPYING README.md CREDITS.md "$staging/"
cp src/vita/logging.h "$staging/src/vita/"
if [[ ${ZLIB_VITA_SOURCE:-} ]]; then
    mkdir -p "$staging/third-party/zlib-vita"
    for file in VITABUILD zlib-no-pic.diff zlib-1.4.tar.xz; do
        cp "$ZLIB_VITA_SOURCE/$file" "$staging/third-party/zlib-vita/"
    done
fi
tar -czf "$out/mother3-gpsp-source.tar.gz" -C "$staging" .
