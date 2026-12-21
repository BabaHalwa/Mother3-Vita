#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail
cd "$(dirname "$0")/.."
out=${1:-private/mother3-v2.0/media}
mkdir -p "$out"

ffprobe -v error -show_streams video/startup.mp4 > "$out/source-video.txt"
# This source is already 960x544/30p YUV420 and AAC-LC stereo at 48 kHz.
# Re-encode only the video and preserve the existing AAC packets and timing.
ffmpeg -hide_banner -loglevel error -y -i video/startup.mp4 -map 0:v:0 -map 0:a:0 \
    -c:v libx264 -threads 2 -profile:v baseline -level:v 3.1 -pix_fmt yuv420p \
    -crf 17 -movflags +faststart -c:a copy "$out/startup.mp4"

for name in menutheme yes no pause confirm; do
    format=$(ffprobe -v error -select_streams a:0 -show_entries stream=sample_rate,channels \
        -of csv=p=0 "sounds/$name.mp3")
    if [[ "$format" != 48000,2 ]]; then
        printf '%s must be stereo at 48 kHz\n' "sounds/$name.mp3" >&2
        exit 1
    fi
    ffmpeg -hide_banner -loglevel error -y -i "sounds/$name.mp3" -map 0:a:0 \
        -c:a pcm_s16le -f s16le "$out/$name.pcm"
done
