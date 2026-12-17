# Mother 3 for Vita using gpSP

The frontend and its logging helper are provided under GPL-2.0-only as part of this application. gpSP is pinned to `6d362f608b1ea758062c8a0720f921946229ecf6`. The build uses its Vita ARM dynarec and the original GBA clock. Distribute the corresponding source archive alongside any distributed VPK.

Install `mother3-gpsp.vpk` (`M3VT00006`) with VitaShell. The Vita VM executable cache uses the upstream Vita implementation and the VPK needs unsafe-homebrew permission. Copy your English v1.3a `mother3.gba` and `gba_bios.bin` into `ux0:data/mother3/`. Triangle toggles aspect-preserving scaling. Select+Start+Triangle saves and exits. The application writes 64 KiB raw battery saves to `mother3-gpsp.sav`; it can import `mother3.srm` or `mother3.sav` on first use. The log is `gpsp-native.log` in the same directory.

From WSL run `bash gpsp-native/build.sh`. This runs at most two compile jobs. For a private build, the VitaSDK and previously built vita2d archive are expected at their workspace paths. To rebuild vita2d from the corresponding source archive, run `make -C audit-src/libvita2d/libvita2d -j2` with the VitaSDK `bin` on `PATH` before invoking the build script.

The audio log reports stereo frames at the source and after resampling, queue depth, clipped samples, underruns, and the audio-only rate correction. Playback starts with 2,048 frames (42.7 ms) buffered at 48 kHz. The host audio test is `c++ -O2 -std=c++17 -pthread gpsp-native/audio_test.cpp -o build-gpsp-native/audio-test && build-gpsp-native/audio-test`.

The Vita audio worker alternates two 64-byte-aligned output blocks and drains the last submission before closing the port. The ownership rule is documented in [RetroArch’s Vita audio fix](https://github.com/libretro/RetroArch/commit/3df09555d4eb807728a684a16f87f7ae9a6a1120).

Run `bash gpsp-native/build.sh --wide` for `build-gpsp-wide/mother3-gpsp-wide.vpk` (`M3VT00007`). Square cycles Enhanced, Original, Automatic, and Forced. Enhanced is the default and animates black borders over the side strips for detected cinematic sequences. Enhanced and Forced use a fixed 284×160 canvas. Saves use the same raw battery file as the stable app.

The read-only field layout was checked with live v1.3a snapshots using camera `0x02001004`, layer info `0x02005C1C`, layer pointers `0x02005C5C`, metatile pointer `0x02009C88`, scroll table `0x0200B4B0`, and map ID `0x020281E4`. Forced mode widens visual overlap at the two scenery calls and four callers of the shared sprite visibility dispatcher. The ARM dynarec emits hooks around the original guest overlap calls. The log counts hook invocations, rejections and admissions, and reports measured side-strip time across sampled frames. Dedicated full-screen text interfaces are centered inside the widescreen canvas. The [upstream widescreen design](https://github.com/josiahg2502-glitch/Mother3Recomp/blob/master/src/m3_widescreen.cpp) informed the field layout and VRAM validation approach.

MOTHER 3 is by Nintendo, Brownie Brown, HAL Laboratory and the original development team. The English translation is by the MOTHER 3 fan translation team. gpSP was created by Exophase and developed by notaz, davidgfnet and the gpSP/libretro contributors. Vita presentation uses libvita2d.
