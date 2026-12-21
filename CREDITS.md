# Mother 3 for Vita — Credits

its december 24th i gotta release this tmrw im genuinely so tired thanks for playing tho!!

## Vita adaptation

BabaHalwa — development, interface, enhancements, menu music and sound effects.

## Original game and English translation

- Shigesato Itoi, Nobuhiro Imagawa, Shogo Sakai, Nintendo, HAL Laboratory, Brownie Brown and the original MOTHER 3 development team. [Original staff credits](https://raido.moe/staff/gba/gba_mother_3.html)
- Clyde "Tomato" Mandelin, JeffMan, Chewy, Lorenzooone and the MOTHER 3 Fan Translation Team. [Team credits](https://mother3.fobby.net/or/) · [English patch updates](https://github.com/Lorenzooone/M3_Eng_1_3)

## Additional supplied translation variants

The compatibility manifest identifies exact user-supplied patched files. Patches, ROMs and game assets are not bundled.

- Spanish v1.21: Jimmytrius and Danionel. [Patch project](https://github.com/DanionelP/Mother-3-Spanish-Translation)
- French v1.9: Mother VF team. [Project](http://mother3vf.free.fr/)
- German v1.2: Madokami. [Patch releases](https://github.com/Madokamiiiiii/Mother3German/releases)
- Brazilian Portuguese v1.0: EarthBound Brasil. [Translation project listing](https://github.com/JumpmanFR/MotherInternational)
- Italian v1.2: snifit. [Project and full team credits](https://snifit.altervista.org/mother-3-in-italiano/)
- Polish v1.1: Voxar. [Maintainer's translation credits](https://github.com/JumpmanFR/MotherInternational)
- Russian v1.06: ThatOneMeganium. [Patch project](https://github.com/ThatOneMeganium/Mother3RUS)
- Optional HQ Audio patch: MusicTheorist. [Patch releases](https://github.com/MusicTheorist/MOTHER-3-HQ-Audio/releases)

## Additional implementation notices

- Brad Conte's public-domain SHA-256 implementation, pinned at `cfbde48414baacf51fc7c74f275190881f037d32`, is used only for exact file identity. [Source](https://github.com/B-Con/crypto-algorithms/tree/cfbde48414baacf51fc7c74f275190881f037d32)
- DejaVu Sans supplements the unchanged Fredoka / Pixelify Sans ASCII atlas where those fonts lack Unicode glyphs. Bitstream Vera and DejaVu notices are retained in `gpsp-native/fonts/dejavu-LICENSE.txt` and the VPK.

## Engine, libraries and tools

- gpSP by Exophase, notaz, davidgfnet and the gpSP and Libretro contributors, pinned at `6d362f608b1ea758062c8a0720f921946229ecf6`. The Vita frontend and the gpSP integration are provided under GPL-2.0. [gpSP source and license](https://github.com/libretro/gpsp/tree/6d362f608b1ea758062c8a0720f921946229ecf6)
- libvita2d by Sergi Granell (xerpi) and contributors, MIT. [Pinned source and license](https://github.com/xerpi/libvita2d/tree/a8f15ab09d5233f0a4e4ad0e8f6ade0da888cbed)
- zlib by Jean-loup Gailly and Mark Adler, zlib license. [VitaSDK zlib package recipe](https://github.com/vitasdk/packages/tree/master/zlib)
- VitaSDK contributors, including the Vita platform headers and system import stubs. Startup playback uses the Vita's native SceAvPlayer API. [VitaSDK](https://vitasdk.org/) · [AVPlayer API](https://docs.vitasdk.org/avplayer_8h.html)
- Libretro and RetroArch contributors provided the reference for asynchronous Vita audio buffer ownership. Rinnegatamante and the vitaGL and OpenFMV contributors provided technical references for AVPlayer and GXM. [RetroArch audio fix](https://github.com/libretro/RetroArch/commit/3df09555d4eb807728a684a16f87f7ae9a6a1120) · [vitaGL AVPlayer sample](https://github.com/Rinnegatamante/vitaGL/blob/master/samples/video_playback/main.c) · [OpenFMV player](https://github.com/Rinnegatamante/OpenFMV/blob/master/player.c)
- FFmpeg and x264 contributors. These are offline tools used to prepare startup video and menu audio. [FFmpeg](https://ffmpeg.org/) · [x264](https://www.videolan.org/developers/x264.html)

## Widescreen research and special thanks

- josiahg2502-glitch and the Mother3Recomp contributors for documenting the widescreen approach. [Mother3Recomp design reference](https://github.com/josiahg2502-glitch/Mother3Recomp/blob/master/src/m3_widescreen.cpp)
- Matthew Stanley (mstan) and the GBARecomp contributors for early experiments. [GBARecomp](https://github.com/mstan/gbarecomp)
- My best friend Deebs
- in_fires

## Startup music

“Landscapes” by Ian Aisling. Music provided by Uppbeat for the optional startup intro. [Track](https://uppbeat.io/music/tracks/ian-aisling/landscapes)

The release includes user-supplied startup video, menu audio and custom LiveArea artwork approved for redistribution. These assets retain their respective authors' rights and are not relicensed under the GPL. ROM and BIOS files are not included.

## Typography

- Fredoka by Milena Brandão, Hafontia and the Fredoka Project Authors. [Font metadata](https://github.com/google/fonts/blob/main/ofl/fredoka/METADATA.pb)
- Pixelify Sans by Stefie Justprince and the Pixelify Sans Project Authors. [Font metadata](https://github.com/google/fonts/blob/main/ofl/pixelifysans/METADATA.pb)
- Both fonts are distributed under the SIL Open Font License 1.1. The complete licenses are included in `gpsp-native/fonts/` and the VPK's `licenses/` directory.
- DejaVu Sans supplies accented/Cyrillic fallback and the lighter popup typography. Its complete license is included in `gpsp-native/fonts/dejavu-LICENSE.txt` and the VPK's `licenses/dejavu.txt`.

## Display shaders

- LCD3x by Gigaherz and Sharp Bilinear Simple by rsn8887 and Themaister (public domain).
- zFast LCD by Greg Hogan (SoltanGris42), GPL-2.0-or-later. Scale2x by Andrea Mazzoleni and CRT Easymode by EasyMode, GPL.
- xBR 2x Fast by Hyllian/Jararaca (MIT) and Bicubic by Team XBMC and Stefanos A. (GPL-2.0-or-later). Upstream notices are retained in the fragment sources generated for the build.
- Vita sources were referenced at `15393d506ef4b340bb87cd38b40f38ff6a941943` and GLSL at `69d34290a8bb300764b7fcf4171c820874c6e09a`. [Vita shader collection](https://github.com/frangarcj/vita-shader-collection/tree/15393d506ef4b340bb87cd38b40f38ff6a941943) · [Libretro GLSL shaders](https://github.com/libretro/glsl-shaders/tree/69d34290a8bb300764b7fcf4171c820874c6e09a)
