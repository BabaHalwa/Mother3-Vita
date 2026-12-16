# Mother 3 for Vita using gpSP

The frontend and its audio and logging helpers are provided under GPL-2.0-only as part of this application. gpSP is pinned to `6d362f608b1ea758062c8a0720f921946229ecf6`. The build uses its Vita ARM dynarec and the original GBA clock. Distribute the corresponding source archive alongside any distributed VPK.

Install `mother3-gpsp.vpk` (`M3VT00006`) with VitaShell. The Vita VM executable cache uses the upstream Vita implementation and the VPK needs unsafe-homebrew permission. Copy your English v1.3a `mother3.gba` and `gba_bios.bin` into `ux0:data/mother3/`. Triangle toggles aspect-preserving scaling. Select+Start+Triangle saves and exits. The application writes 64 KiB raw battery saves to `mother3-gpsp.sav`; it can import `mother3.srm` or `mother3.sav` on first use. The log is `gpsp-native.log` in the same directory.

From WSL run `bash gpsp-native/build.sh`. This runs at most two compile jobs. For a private build, the VitaSDK and previously built vita2d archive are expected at their workspace paths. To rebuild vita2d from the corresponding source archive, run `make -C audit-src/libvita2d/libvita2d -j2` with the VitaSDK `bin` on `PATH` before invoking the build script.

MOTHER 3 is by Nintendo, Brownie Brown, HAL Laboratory and the original development team. The English translation is by the MOTHER 3 fan translation team. gpSP was created by Exophase and developed by notaz, davidgfnet and the gpSP/libretro contributors. Vita presentation uses libvita2d.
