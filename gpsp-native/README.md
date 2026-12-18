# Mother 3 for Vita using gpSP

The frontend and its logging helper are provided under GPL-2.0-only as part of this application. gpSP is pinned to `6d362f608b1ea758062c8a0720f921946229ecf6`. The build uses its Vita ARM dynarec and the original GBA clock. Distribute the corresponding source archive alongside any distributed VPK.

The quick menu uses Fredoka and Pixelify Sans under the SIL Open Font License. Their license texts and static font instances are in `fonts/`. With Pillow installed, run `python3 gpsp-native/fonts/bake.py` to regenerate the packaged glyph atlas.

See the [installation and controls](../README.md). Exit Game saves battery progress. The application writes 64 KiB raw battery saves to `ux0:data/mother3/mother3-gpsp.sav` and can import `mother3.srm` or `mother3.sav` on first use.

From WSL, set `VITASDK` to your SDK path and run `bash gpsp-native/build.sh --wide` from the source archive root. The build uses CMake, Ninja, Python 3, GNU Make, the VitaSDK zlib package and the bundled gpSP and libvita2d sources. Install the VitaSDK dependency packages required by the bundled libvita2d Makefile. The build uses at most two compile jobs and produces `build-gpsp-wide/mother3-gpsp-wide.vpk` with title ID `M3VT00007`. The archive includes the zlib source and VitaSDK package recipe under `third-party/zlib-vita/`.

To build a private package, use FFmpeg and FFprobe to prepare your own media with `bash gpsp-native/prepare_media.sh` and set `GPSP_PRIVATE_MEDIA_DIR="$PWD/private/mother3-v2.0/media"`. You can also set `GPSP_PRIVATE_LIVEAREA_DIR="$PWD/sce_sys"` to use your own custom artwork. Leave both variables unset for the redistribution build. A private `CREDITS.md` placed in the media directory is used in the private VPK.

The audio log reports stereo frames at the source and after resampling, queue depth, clipped samples, underruns, and the audio-only rate correction. Playback starts with 2,048 frames (42.7 ms) buffered at 48 kHz. The host audio test is `c++ -O2 -std=c++17 -pthread gpsp-native/audio_test.cpp -o build-gpsp-native/audio-test && build-gpsp-native/audio-test`.

The Vita audio worker alternates two 64-byte-aligned output blocks and drains the last submission before closing the port. The ownership rule is documented in [RetroArch’s Vita audio fix](https://github.com/libretro/RetroArch/commit/3df09555d4eb807728a684a16f87f7ae9a6a1120).

For the experimental display shaders, run `python3 gpsp-native/shaders/prepare.py path/to/vita-shader-collection/shaders path/to/output` with the revision listed in CREDITS.md. Compile each numbered Cg fragment to GXP offline and set `GPSP_SHADER_DIR` to that output directory when building the VPK. The Vita loads the precompiled fragments. The `display shader=` log line records the selected effect, samples, mean draw time and mean GPU wait time using the existing frame timer. Compare steady gameplay in the same scene at the same scale.

Run `bash gpsp-native/build.sh --wide` for `build-gpsp-wide/mother3-gpsp-wide.vpk` (`M3VT00007`). Square toggles Normal and Enhanced. Enhanced is the default. Both modes share a fixed 284x160 canvas and animate the borders when changing framing. The quick menu provides five state slots with thumbnails. State files live under `ux0:data/mother3/states/` and require the same ROM, BIOS and pinned core format. Battery saves remain separate.

The read-only field layout was checked with live v1.3a snapshots using camera `0x02001004`, layer info `0x02005C1C`, layer pointers `0x02005C5C`, metatile pointer `0x02009C88`, scroll table `0x0200B4B0`, and map ID `0x020281E4`. Enhanced widens visual overlap at the two scenery calls and four callers of the shared sprite visibility dispatcher. The ARM dynarec emits hooks around the original guest overlap calls. The log counts hook invocations, rejections and admissions, and reports measured side-strip time across sampled frames. Dedicated full-screen text interfaces are centered inside the widescreen canvas. The [upstream widescreen design](https://github.com/josiahg2502-glitch/Mother3Recomp/blob/master/src/m3_widescreen.cpp) informed the field layout and VRAM validation approach.

MOTHER 3 is by Nintendo, Brownie Brown, HAL Laboratory and the original development team. The English translation is by the MOTHER 3 fan translation team. gpSP was created by Exophase and developed by notaz, davidgfnet and the gpSP/libretro contributors. Vita presentation uses libvita2d.
