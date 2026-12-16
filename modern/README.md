# Vita modern HLE

From WSL at `/mnt/c/funnyapps/Mother3-Vita`, using the existing VitaSDK and toml++ checkout:

```bash
export VITASDK=/home/halwa/vitasdk
bash modern/prepare.sh
cmake -S audit-src/mstan-hybrid -B build-modern-host -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DGBARECOMP_TOMLPP_INCLUDE_DIR="$PWD/audit-src/tomlplusplus"
cmake --build build-modern-host --target gba_recompile --parallel 2
# If the synthetic fixture is absent, run bash experiments/gpsp-hybrid/run.sh first.
bash modern/generate.sh
cmake -S modern -B build-modern-vita -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
  -DMOTHER3_MODERN_SYNTHETIC=ON -DMOTHER3_MODERN_AOT_DIR="$PWD/private/modern-hle/fixture"
cmake --build build-modern-vita --parallel 2
```

Install `build-modern-vita/mother3-modern.vpk` (`M3VT00005`) to exercise the built-in synthetic ROM. The matching ELF is `build-modern-vita/mother3-modern`. The screen is blank by design. Collect `ux0:data/mother3/modern-hle.log` after several seconds. No BIOS or other input file is needed for the fixture.

For a separately prepared private English v1.3a HLE corpus, use the same packaging command with `-B build-modern-cart -DMOTHER3_MODERN_SYNTHETIC=OFF -DMOTHER3_MODERN_AOT_DIR="$PWD/private/modern-hle/cart"`, then `cmake --build build-modern-cart --parallel 2`. The directory must contain the modern dispatch table and shards plus `rom.sha256` from the corpus input. The corrected profile is `config/mother3-en-1.3a.toml`. The cartridge app (`M3VT00004`) reads `mother3.gba` and `gba_bios.bin` in `ux0:data/mother3/` and keeps its own `mother3-modern.sav`. HLE services remain enabled with the local BIOS available for uncovered calls. Keep the corpus, input images and derived executable private. The VPK includes the relevant upstream license notices.

The Vita target selects upstream HLE block timing, direct work RAM, firmware services and the tile-span software compositor. The separate experimental `GBARECOMP_NATIVE_REGIONS` mode is incompatible with HLE at this revision. `blocks_accepted` and `batch_slots_accepted` report accepted multi-instruction runs and their advertised slots. `native_guest_insns` reports the generator's guest instruction accounting. `cpu_dispatch_wall_us` includes device work and any host work performed from inside dispatch. `device_us` includes `ppu_us`.

Run the headless comparison with `bash modern/benchmark/run.sh`. The old runtime needs its existing local BIOS. The synthetic workload counts aligned ARM EWRAM read/add/write loops and checks the pending timer interrupt over eight steady-state video frames. Timing per write and time per frame answer different questions. The fixture starts the gpSP window at frame wrap and the runtime windows at VBlank, so startup phase and instruction-boundary rounding can differ by a few cycles.
