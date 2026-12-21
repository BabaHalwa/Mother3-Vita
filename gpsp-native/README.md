# Mother 3 v2.3 — build and source notes

The frontend, integration and logging helper are GPL-2.0-only. gpSP is pinned to `6d362f608b1ea758062c8a0720f921946229ecf6`; libvita2d is pinned to `a8f15ab09d5233f0a4e4ad0e8f6ade0da888cbed`. Dependencies are bundled in the corresponding-source archive. Distribute that archive alongside the VPK. See [installation and controls](../README.md), [release notes](../RELEASE_NOTES_v2.3.md) and [credits](../CREDITS.md).

## Building the release archive under WSL

Install VitaSDK and its libvita2d dependencies (including zlib, libpng, libjpeg and FreeType), CMake, Ninja, GNU Make, Python 3 and Git. Set `VITASDK` if your installation differs from `/home/halwa/vitasdk`.

```sh
export VITASDK=/path/to/vitasdk
export PATH="$VITASDK/bin:$PATH"
bash gpsp-native/build.sh --wide
```

The script uses at most two compilation jobs, the Vita ARM dynarec and the original GBA clock. It builds `build-gpsp-wide/mother3-gpsp-wide.vpk` with title **Mother 3**, title ID `M3VT00007` and APP_VER `02.30`; `build-gpsp-wide/mother3-gpsp` is its matching ELF. No ROM or BIOS is needed to compile the application. The archive includes zlib 1.4 source, its Vita patch and the VitaSDK package recipe under `third-party/zlib-vita/`.

The release archive's `release-assets/` contains the approved runtime media, LiveArea assets and the exact numbered Cg/GXP shaders used in the release. `build.sh` automatically selects these assets. They retain their respective authors' rights, as described in CREDITS.md. ROMs, BIOS files, saves, logs and crash dumps are excluded.

For a source-only Git checkout, `build.sh` retrieves the pinned dependencies if absent. Set `GPSP_PRIVATE_MEDIA_DIR`, `GPSP_PRIVATE_LIVEAREA_DIR` and `GPSP_SHADER_DIR` to your own prepared runtime directories. The repository-root CREDITS.md supplies the packaged credits. Keep license purchase codes and other private records out of it. `prepare_media.sh` prepares user-supplied media using FFmpeg/FFprobe; it is not required when using the bundled runtime assets. The font atlas and its Fredoka/Pixelify Sans font sources and OFL notices are included in `fonts/`.

## Shaders and licenses

Precompiled shader programs require no extra dependency for building or running the release. Their exact corresponding sources are `release-assets/shaders/0.cg` through `4.cg`. `shaders/prepare.py` generates adaptations from the pinned references listed in CREDITS.md. To recompile modified Cg sources, use an external Vita-compatible offline compiler, for example `shacc --fragment input.cg output.gxp`, then set `GPSP_SHADER_DIR` to the output directory. Proprietary platform compiler modules are not included. Shader author notices appear in the Cg sources and `licenses/shaders.txt`.

## Runtime and safety

The software GBA renderer, ARM dynarec, native Vita audio, widescreen hooks and guest timing remain part of the pinned integration. `prepare_core.py` and `prepare_wide_core.py` apply the engine changes. `prepare_vita2d.py` generates build-local allocation guards without changing the upstream checkout. The renderer requests a 1 MiB drawing pool, with a checked smaller fallback, and caches programmatic interface icons. Pool, uniform and index failures drop affected draws safely; the pool is never reset mid-frame by the frontend.

Automatic checkpoints, manual states and the dedicated quick slot use the existing emulation-thread serializer and background storage worker. Compression/checksums/file writes operate on immutable snapshots. State loading validates the core layout and preserves current battery RAM. State format and core identity are pinned; interchange with other gpSP versions is not assumed. See the player README for Auto-resume modes and checkpoint intervals.

Fast-forward limits are 2x–5x. Automatic/Aggressive core-level frameskip skips rasterization while retaining guest CPU, timer, DMA, IRQ, affine-reference and actor-visibility updates. Presentation uses wall-clock scheduling. Accelerated audio uses filtered, phase-continuous resampling adapted to achieved speed, with a Muted alternative. The existing aligned ping-pong audio buffers remain owned until hardware consumption is complete. The implementation was informed by [RetroArch's audio driver](https://github.com/libretro/RetroArch/blob/master/audio/audio_driver.c) and [Vita audio ownership fix](https://github.com/libretro/RetroArch/commit/3df09555d4eb807728a684a16f87f7ae9a6a1120).

## Focused host checks

The standalone tests `frontend_input_test.cpp`, `frameskip_test.cpp`, `fast_audio_test.cpp`, `auto_resume_test.cpp`, `auto_save_notice_test.cpp` and `touch_shortcuts_test.cpp` compile as C++17 programs. `audio_test.cpp` also needs `-pthread`. `python3 gpsp-native/test_drawing_pool.py` uses host C++, zlib and address/undefined-behavior sanitizers to stress the actual guarded drawing code, all editor layouts, transitions, failure injection and saved-layout reopening. Host tests do not replace physical Vita verification.

`source-bundle.sh` produces a source bundle. Set `ZLIB_VITA_SOURCE` to the zlib recipe/source directory and `GPSP_RELEASE_ASSETS_DIR` to the approved asset tree to include the release's build inputs. The five manual states, quick state, auto-resume and battery save remain separate under `ux0:data/mother3/`; settings migrate by checked format prefixes. Diagnostic logs report requested/achieved fast-forward speed, rendered FPS, audio health, checkpoint costs and drawing-pool usage.

The read-only v1.3a field layout uses camera `0x02001004`, layer information `0x02005C1C`, layer pointers `0x02005C5C`, metatile pointer `0x02009C88`, scroll table `0x0200B4B0` and map ID `0x020281E4`. ARM dynarec hooks widen visual overlap without expanding unrelated simulation. The [Mother3Recomp design reference](https://github.com/josiahg2502-glitch/Mother3Recomp/blob/master/src/m3_widescreen.cpp) informed the independently implemented renderer. Its source is not included in this GPL project.


## Multilingual compatibility

See [the compatibility matrix](MULTILINGUAL_COMPATIBILITY.md) and `rom_manifest.json`. Runtime identities are generated by `generate_rom_manifest.py`; native strings by `locales/generate.py`. CMake checks both catalogs without reading a ROM. SHA-256 uses the bundled public-domain Brad Conte implementation; no OpenSSL dependency is added.

The original `fonts/strawberry.bin` remains byte-identical. To edit translations, change `locales/catalog.json`, run its generator, then run `fonts/bake_unicode.py` with Pillow and fontTools installed. The shipped `fonts/unicode.bin` is already baked, validated and requires no user-side font dependencies. DejaVu Sans supplements missing glyphs with its license retained.

Host test entry points are `rom_identity_test.cpp`, `localization_test.cpp`, `variant_storage_test.cpp` and `variant_runtime_test.cpp`. Link the latter against a prepared host gpSP build; pass a ROM and its own private raw state. Use the existing POSIX Vita I/O and drawing adapters for frontend tests. Private local scripts/results are under `build-gpsp-wide/multilingual/` and `private/multilingual/`; neither fixtures nor ROMs are source-distribution inputs.

## Christmas interface update

The HQ warning uses `fonts/notice.bin`, prebaked by `fonts/bake_notice.py` from the bundled licensed fonts. Regular body text, emphasis and an oblique signature are available in every supported interface language. The shipped atlas requires no extra runtime dependency; Pillow/fontTools are needed only to regenerate it.

The sound choice is an appended settings byte: old files retain their preferences and default to Original. Original confirmations use the existing `yes.pcm`; Alternate uses `confirm.pcm`. The choice travels atomically with its audio event so previews cannot race against a preference change. Navigation audio and device-buffer ownership remain unchanged. `confirmation_sound_test.cpp` covers migration, controller/touch previews, persistence and invalid-field recovery; `hq_warning_test.cpp` covers the localized startup dialog and credits scrolling.
