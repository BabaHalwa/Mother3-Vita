# Phase 2 implementation report

## Result

The target image is **English fan translation v1.3a**. Phase 2 adds a separate Vita build with a native host backend and a ROM-free diagnostic package. The gameplay entry point requires a matching private ahead-of-time (AOT) corpus and a verified user BIOS. Stock Vita 1000 speed, device audio latency and game coverage remain unmeasured.

## Cartridge identity and patch comparison

The file at `rom/mother3.gba` was opened read-only.

| Field | Result |
| --- | --- |
| Size | 33,554,432 bytes (32 MiB) |
| SHA-1 | `29a9a370e2996e5378ffd1220a783692bbd8a4b0` |
| SHA-256 | `2a5f0177cf5a69848d13a3d0997208686c650ed77e81bf0733c77dc5b4249aef` |
| CRC32 | `e73b0f7d` |
| Revision | English v1.3a, serial A3UJ |

The release name on the translation maintainer’s GitHub still says “v1.3” and lists a November 2023 update. Its UPS output CRC32 and the local SHA-1 match the v1.3a database entry. The original translation-site v1.3 patch targets CRC32 `8a3bc5a8`, which corresponds to the SHA-1 accepted by Josiah's `tools/regen.sh`. The database lists `v1.3+fix` separately at CRC32 `0e013b7b`. The requested Romhacking.net page was unreachable during the audit. The patch files came from the translation site and maintainer release. [Original translation release](https://mother3.fobby.net/) · [Updated UPS release](https://github.com/Lorenzooone/M3_Eng_1_3/releases/tag/1.3) · [Revision checksums](https://github.com/libretro/libretro-database/blob/master/metadat/hacks/Nintendo%20-%20Game%20Boy%20Advance.dat)

`tools/rom_revision.py` verifies each UPS patch's own CRC32, then compares its XOR masks. Both patches specify the same 32 MiB Japanese source at CRC32 `42ac9cb9` and produce the same length. Comparing the masks gives exact differences between the outputs without reconstructing either output. The older UPS SHA-256 is `245ac5db9206461166219fa7faf99602dedb3683bc577be5824c94609ce581a0` and the newer UPS SHA-256 is `9b092b7c8d57d76f827f634f9c7a438586173fd45d76c93f090da9670fafa39c`.

- **4,280 bytes differ across 252 contiguous ranges.** A Thumb `BL` at `0x080604ce` calls `0x0812bc76` in v1.3 and `0x0812bc82` in v1.3a. This is an executable control-flow change at the same call site. Other changes fall inside the old boundary ranges starting at `0x0802454c` and `0x08078410` and in the high cartridge area around `0x09f8f000`. The audit treats both code and data as revision-sensitive.
- **None of Josiah's five declared ROM-to-IWRAM copy source ranges overlap changed bytes.** This validates the source bytes of the copied IRQ, sound, OAM and field routines. Their runtime destinations and calling conditions still need v1.3a trace confirmation.
- Equal image size, serial and known IWRAM source bytes establish those properties only. The patch comparison does not prove all injected function entry addresses, jump targets, RAM references or the static resume map. It is unsafe to reuse a v1.3 corpus or retag its v1.3 trace and symbol overlays. `config/mother3-en-1.3a.toml` establishes a separately hash-gated candidate with the observed immutable copy ranges. Full AOT coverage remains an acceptance gate.

To reproduce the read-only identification and patch comparison:

```sh
python3 tools/rom_revision.py identify rom/mother3.gba
python3 tools/rom_revision.py compare private/translation-audit/v13.zip \
  private/translation-audit/v13a.ups \
  --config audit-src/josiahg2502-glitch-Mother3Recomp/game.toml
```

## Runtime and frontend

`CMakeLists.txt` requires the Phase 1 Josiah, GBARecomp and ARM-core commits. It takes the Vita source list from the pinned engine, replaces the SDL `HostWindow` and desktop TCP sources, and removes all three overlay compilation/load sources. `src/vita/overlay_disabled.cpp` supplies the API shims for a permanently absent overlay tier. GBARecomp's Stage 1 interpreter bridge and its miss reporting remain linked. `cmake/DispatchCounters.cmake` instruments successful static dispatch table and byte-verified RAM-template lookups in the build directory. Desktop sources and targets are separate.

The Vita executable uses non-PIC engine objects. The first full runtime ELF linked, but `vita-elf-create` rejected relocation type 25 (`R_ARM_BASE_PREL`) from the upstream PIC defaults. Disabling PIC for the Vita CPU, hardware, runtime and debug archives fixed conversion. The Vita link map still shows SceNet references from VitaSDK newlib's shared POSIX syscall and poll implementation. The application has no TCP debug server or networking feature enabled.

- **Display and timing.** Two CDRAM framebuffers present the native 240×160 RGB888 output as a 720×480 rectangle at (120, 32), with integer pixel replication. The inherited `FramePacer` retains the GBA rate of 16,777,216 ÷ 280,896 ≈ 59.7275 Hz. Next-vblank presentation can skip a host update if a submitted buffer is pending. Guest cycle pacing remains independent of the display.
- **Controls.** D-pad and left analogue stick move, Cross and Circle map to A and B, shoulder buttons map to L and R, and Start and Select map directly. Select + Triangle toggles the three diagnostic bars in the border. Select + Start + Triangle exits so the runtime can flush saves.
- **Audio.** The Vita backend accepts cycle-timed mono blocks from the engine. A streaming linear resampler feeds a 48 kHz stereo SceAudioOut worker through a bounded SPSC queue. Its 256-sample block is about 5.33 ms and startup waits for three blocks. The queue reports underruns and dropped samples. Actual latency and behavior under sustained load need hardware measurement.
- **Storage and diagnostics.** The private runner uses `ux0:data/mother3/mother3.gba`, `gba_bios.bin` and `mother3.sav`. The engine supplies the 64 KiB Flash512 save path and safe-replacement logic. `runtime.log` reports host cadence, memory, queue health and guest counters. `coverage.json` and `misses.toml.frag` report the upstream interpreter and dispatch miss data. Static lookup counts exclude direct generated calls and cannot express an instruction-level coverage percentage. `diagnostic.log` is independent of the cart and uses a synthetic file round-trip and frontend pattern.
- **Memory bounds.** The gameplay runner configures a 2 MiB main thread stack and a 96 MiB newlib heap. The upstream `run_game` puts `GbaBus` on the stack, including 256 KiB EWRAM, 32 KiB IWRAM and 96 KiB VRAM arrays. It also copies the up-to-32 MiB cartridge buffer through `bus.set_rom` while retaining the original vector. These sizes inform the initial reservations and still need measurement under a full corpus. [Vita toolchain module symbols](https://github.com/vitasdk/vita-toolchain#vita-elf-create)

### BIOS gate

The pinned `src/runtime/runtime.cpp:1490–1570` requires a BIOS image even with HLE requested. `src/runtime/bios_hle.cpp:466–508` covers math, copy, decompression and selected sound SWIs, with unhandled SWIs returning to firmware. It has no HLE cases for IntrWait and VBlankIntrWait, and `src/armv4t/runtime_arm.cpp:1736` still enters IRQ firmware at `0x18`. The earlier HLE is therefore insufficient for a BIOS-free configuration. The Vita entry point verifies a user BIOS against the canonical SHA-1. If no private recompiled BIOS is supplied, the pinned engine enables its hybrid HLE path and relies on the BIOS image and interpreter on unsupported firmware paths. The audit found no user BIOS. Recompiled BIOS or a separately qualified upstream firmware-free service path remains important for timing.

## Bring-your-own-ROM distribution

A ROM-only drop-in workflow and a fully static game executable require different preparation stages. GBARecomp's native dispatch table points to ordinary linked code. Copying a cartridge data file to the Vita cannot populate that table. The proposed public deliverable is source and the ROM-free diagnostic VPK. A playable release depends on a separately qualified private AOT workflow and a user BIOS under the pinned engine.

1. Apply the translation patch identified above to a permitted Japanese cartridge dump. Verify the patched file with `tools/rom_revision.py identify`.
2. Copy it to `ux0:data/mother3/mother3.gba`. The pinned engine also requires a verified `gba_bios.bin` from the user's own hardware or another permitted source.
3. A PC-side workflow supplies the independently prepared and reviewed v1.3a AOT output to the Vita toolchain. The build hook accepts its generated shards, dispatch table and `rom.sha256` identity file through `-DMOTHER3_AOT_DIR=/private/path`. It can also accept a private generated BIOS through `-DGBARECOMP_GENERATED_BIOS_DIR=/private/path`. The hash stamp must be recorded from the generator's input at preparation time. It is a provenance contract with the preparation tool, not proof derived from the existing C++ format.
4. Install the resulting local private VPK. A future preparation utility should perform fingerprinting, pinned-tool verification, private generation, compile and packaging as one command. A public CI job uses only original synthetic fixtures and an explicit source or diagnostic-VPK allowlist.

`.gitignore` excludes `rom/`, `private/`, all audit and build trees, ROM/BIOS extensions, patches, generated cartridge/firmware units and VPKs. `python3 tools/export-source.py out/mother3-vita-source.zip` includes only the named authored sources, documentation and credits. The diagnostic VPK has its own fixed input list. Never publish the private VPK, build logs containing byte dumps, private generated objects, translation patch files, saves, or firmware. No game-derived executable or BIOS corpus was produced in this phase. See [CREDITS.md](CREDITS.md) and the Phase 1 license review.

## Tests and remaining checks

From WSL, `bash tools/build-vita.sh` builds the already prepared audit checkout. For a separate source workspace, check out Josiah's `d50215580540f08d093c8decc478838f26b7e9ae`, run its `python3 tools/setup_deps.py` to fetch and apply the locked dependencies, then pass `-DMOTHER3_UPSTREAM=/path/to/Mother3Recomp` to `tools/build-vita.sh`. Use GCC 15.2.0 from the verified `/usr/local/vitasdk` snapshot. The default output directory is `build-vita/`.

- The unchanged WSL desktop reference rebuilt successfully and all eight selected upstream tests passed again. The source audit also verified all 22 files covered by the pinned engine patch via a temporary Git index.
- The v1.3a candidate generator configuration rejected a same-size synthetic image at the SHA-1 gate and emitted no files. The actual game ROM was fingerprinted without booting it.
- VitaSDK built the full runtime link-check ELF and converted it to a VELF. The linked interpreter and dispatch counters were inspected. The ROM-free [diagnostic VPK](build-vita/mother3-vita-diagnostic.vpk) contains only the executable, application metadata, credits and the engine notice. The source exporter produced an 18-file source-only test archive.
- The application has not run on a physical Vita. The remaining qualification is a private v1.3a coverage run using the verified BIOS, followed by a stock Vita 1000 test of display, input, sleep/resume and saves, and a battle combo latency run that measures audio underruns and drift.
