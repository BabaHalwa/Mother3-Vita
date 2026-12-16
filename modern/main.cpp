#include "runtime.h"
#include "logging.h"
#include <cstdio>
#include <cstdlib>
#include <new>

extern "C" const unsigned kDispatchTableLen;
extern "C" {
extern const unsigned sceUserMainThreadStackSize = 2 * 1024 * 1024;
unsigned _newlib_heap_size_user = 96 * 1024 * 1024;
}

int main() {
    vita::start_log("ux0:data/mother3/modern-hle.log");
    if (!kDispatchTableLen) {
        std::fputs("Modern HLE requires a generated cartridge corpus.\n", stderr);
        return 1;
    }
#ifdef MOTHER3_MODERN_SYNTHETIC
    constexpr char image[] = "app0:/fixture.gba";
    constexpr char bios[] = "";
    constexpr char identity[] = MOTHER3_MODERN_FIXTURE_SHA1;
    constexpr char name[] = "Synthetic modern HLE fixture";
    constexpr char save[] = "ux0:data/mother3/modern-fixture.sav";
#else
    constexpr char image[] = "ux0:data/mother3/mother3.gba";
    constexpr char bios[] = "ux0:data/mother3/gba_bios.bin";
    constexpr char identity[] = "29a9a370e2996e5378ffd1220a783692bbd8a4b0";
    constexpr char name[] = "MOTHER 3 (English v1.3a)";
    constexpr char save[] = "ux0:data/mother3/mother3-modern.sav";
#endif
    setenv("GBARECOMP_SELFHEAL_RECOMPILE", "0", 1);
#ifndef MOTHER3_MODERN_SYNTHETIC
    setenv("GBARECOMP_SAVE_TYPE", "flash512", 1);
#endif
    std::fprintf(stderr, "[modern-hle] static_entries=%u block_timing=HLE picture=software_scanlines\n",
                 kDispatchTableLen);
    gbarecomp::RunOptions opts;
    opts.builtin_game_name = name;
    opts.builtin_rom_sha1 = identity;
#ifdef MOTHER3_MODERN_SYNTHETIC
    opts.bios_free_supported = true;
#else
    opts.builtin_rom_crc32 = 0xe73b0f7du;
#endif
    const char* args[]{"app0:/eboot.bin", "--window", "--rom", image, "--bios", bios,
                       "--bios-skip-intro", "--save-path", save};
    char* argv[sizeof(args) / sizeof(*args) + 1]{};
    for (unsigned i = 0; i < sizeof(args) / sizeof(*args); ++i)
        argv[i] = const_cast<char*>(args[i]);
    try {
        return gbarecomp::run_game(sizeof(args) / sizeof(*args), argv, opts);
    } catch (const std::bad_alloc&) {
        vita::startup_checkpoint("modern runtime memory allocation failed");
        return 1;
    }
}
