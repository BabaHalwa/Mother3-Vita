#include "gba_bios.h"
#include "logging.h"
#include "performance.h"
#include "runtime.h"
#include "runtime_arm.h"
#include "self_heal.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <string>

extern "C" const unsigned kDispatchTableLen;
extern "C" const unsigned kBiosDispatchTableLen;
extern "C" {
// The pinned runtime places GbaBus and its working RAM on the main stack,
// and holds two 32 MiB ROM buffers during startup.
extern const unsigned sceUserMainThreadStackSize = 2 * 1024 * 1024;
unsigned _newlib_heap_size_user = 96 * 1024 * 1024;
}
extern std::uint64_t vita_static_ram_dispatches;
extern std::uint64_t vita_static_table_dispatches;
extern std::uint64_t vita_static_bios_dispatches;

namespace {

void report_guest() {
    static unsigned frames = 0;
    if (++frames % 120 != 0) return;
    std::printf("guest_frames=%u guest_cycles=%llu static_cart_hits=%llu static_bios_hits=%llu "
                "static_ram_calls=%llu interpreter_insns=%llu distinct_misses=%u\n",
                frames, g_runtime_cycles,
                static_cast<unsigned long long>(vita_static_table_dispatches),
                static_cast<unsigned long long>(vita_static_bios_dispatches),
                static_cast<unsigned long long>(vita_static_ram_dispatches),
                static_cast<unsigned long long>(gbarecomp::self_heal_interpreted_insns()),
                gbarecomp::self_heal_distinct_misses());
    std::fflush(stdout);
}

}  // namespace

int main() {
    constexpr char rom[] = "ux0:data/mother3/mother3.gba";
    constexpr char bios_path[] = "ux0:data/mother3/gba_bios.bin";
    constexpr char save[] = "ux0:data/mother3/mother3.sav";
    constexpr char sha1[] = "29a9a370e2996e5378ffd1220a783692bbd8a4b0";
#ifdef MOTHER3_INTERPRETER_ONLY
    vita::start_log("ux0:data/mother3/interpreter.log");
    std::printf("Mother3 Vita | English 1.3a | interpreter-only\n");
    if (kDispatchTableLen != 0 || setenv("GBARECOMP_FORCE_INTERP", "1", 1) != 0) {
        std::fprintf(stderr, "Could not safely initialize interpreter-only execution.\n");
        return 1;
    }
#else
    vita::start_log("ux0:data/mother3/runtime.log");
    std::printf("Mother3 Vita | English 1.3a | cart_entries=%u bios_entries=%u\n",
                kDispatchTableLen, kBiosDispatchTableLen);
    if (!kDispatchTableLen) {
        std::fprintf(stderr, "Missing a private static cartridge corpus for English 1.3a.\n");
        return 1;
    }
    if (setenv("GBARECOMP_FORCE_INTERP", "0", 1) != 0) {
        std::fprintf(stderr, "Could not select static dispatch.\n");
        return 1;
    }
    vita::configure_performance();
    SceIoStat pip_override{};
    if (sceIoGetstat("ux0:data/mother3/bench-no-present-in-place", &pip_override) >= 0) {
        setenv("GBARECOMP_PRESENT_IN_PLACE", "0", 1);
        vita::startup_checkpoint("present-in-place bypass active");
    }
#endif

    vita::startup_checkpoint("validating user BIOS");
    gba::GbaBios bios;
    std::string error;
    if (!bios.load_from_file(bios_path, gba::GbaBios::kExpectedSha1, &error)) {
        std::fprintf(stderr, "A verified user BIOS is required: %s\n", error.c_str());
        return 1;
    }

    setenv("GBARECOMP_SAVE_TYPE", "flash512", 1);
    setenv("GBARECOMP_COVERAGE_JSON", "ux0:data/mother3/coverage.json", 1);
    setenv("GBARECOMP_MISS_FRAG", "ux0:data/mother3/misses.toml.frag", 1);
    setenv("GBARECOMP_SELFHEAL_RECOMPILE", "0", 1);

    gbarecomp::RunOptions options;
    options.builtin_game_name = "MOTHER 3 (English 1.3a)";
    options.builtin_rom_sha1 = sha1;
    options.builtin_rom_crc32 = 0xe73b0f7du;
    options.vblank_frame = report_guest;
#ifdef MOTHER3_INTERPRETER_ONLY
    options.show_fps_by_default = true;
#endif

    std::string args[]{
        "app0:/eboot.bin", "--window", "--rom", rom, "--bios",
        bios_path, "--save-path", save, "--rom-sha1", sha1,
#ifdef MOTHER3_INTERPRETER_ONLY
        "--no-bios-hle", "--no-bios-skip-intro",
#endif
    };
    std::array<char*, std::size(args) + 1> argv{};
    for (std::size_t i = 0; i < std::size(args); ++i) argv[i] = args[i].data();
    vita::startup_checkpoint("entering GBA runtime");
    try {
        return gbarecomp::run_game(static_cast<int>(std::size(args)), argv.data(), options);
    } catch (const std::bad_alloc&) {
        vita::startup_checkpoint("runtime memory allocation failed");
        return 1;
    }
}
