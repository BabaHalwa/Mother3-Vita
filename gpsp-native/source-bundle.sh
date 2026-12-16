#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail
cd "$(dirname "$0")/.."
repo=$PWD
out="$repo/build-gpsp-native"
revision=6d362f608b1ea758062c8a0720f921946229ecf6
vita2d_revision=a8f15ab09d5233f0a4e4ad0e8f6ade0da888cbed
staging=$(mktemp -d "$out/source.XXXXXXXX")
mkdir -p "$staging/audit-src/gpsp-hybrid" "$staging/audit-src/libvita2d" "$staging/src/vita"
git -C audit-src/gpsp-hybrid archive "$revision" | tar -x -C "$staging/audit-src/gpsp-hybrid" \
    --exclude=bios/open_gba_bios.bin
printf '%s\n' "$revision" > "$staging/audit-src/gpsp-hybrid/REVISION"
git -C audit-src/libvita2d archive "$vita2d_revision" | tar -x -C "$staging/audit-src/libvita2d"
cp -a gpsp-native "$staging/"
cp src/vita/{audio_output.cpp,audio_output.h,logging.h} "$staging/src/vita/"
tar -czf "$out/mother3-gpsp-source.tar.gz" -C "$staging" .
