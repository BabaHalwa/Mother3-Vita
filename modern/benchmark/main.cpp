#include "gba_bus.h"
#include "runtime.h"
#include "runtime_arm.h"
#include "runtime_bus_bridge.h"
#ifndef OLD_RUNTIME
#include "runtime_stats.h"
#endif

#include <chrono>
#include <cstdint>
#include <cstdio>

namespace {
using Clock = std::chrono::steady_clock;
Clock::time_point start;
unsigned frame;
unsigned long long cycles;
std::uint32_t writes;
bool complete;

std::uint16_t input(const gbarecomp::TouchFrameInfo*) {
    auto& bus = *gbarecomp::active_bus();
    if (++frame == 1) {
        bus_write_u16(0x04000100, 0xff00);
        bus_write_u16(0x04000102, 0x00c0);
    } else if (frame == 2) {
        start = Clock::now();
        cycles = g_runtime_cycles;
        writes = bus.read32(0x02000000);
    } else if (frame == 10) {
        const auto us = std::chrono::duration_cast<std::chrono::microseconds>(
            Clock::now() - start).count();
        const auto elapsed = g_runtime_cycles - cycles;
        const auto delta = bus.read32(0x02000000) - writes;
        const bool timer = (bus.read16(0x04000202) & 8) != 0;
        std::printf("fixture window_frames=8 cycles=%llu EWRAM_writes=%u timer_if=%u host_us=%lld\n",
            elapsed, delta, unsigned(timer), static_cast<long long>(us));
        complete = delta != 0 && timer && elapsed >= 8 * 280896 - 64 && elapsed <= 8 * 280896 + 64;
#ifndef OLD_RUNTIME
        std::printf("fixture block_boundaries=%llu native_guest_insns=%llu\n",
            static_cast<unsigned long long>(g_gba_stage.block_boundaries),
            static_cast<unsigned long long>(g_runtime_compiled_guest_instructions));
        complete = complete && g_gba_stage.block_boundaries && g_runtime_compiled_guest_instructions;
#endif
    }
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    gbarecomp::RunOptions options;
    options.builtin_game_name = "Synthetic RAM counter";
    options.builtin_rom_sha1 = "f436020dbab5732e0ca4d3c0f65a40cbe591d27a";
    options.input_frame = input;
#ifndef OLD_RUNTIME
    options.bios_free_supported = true;
#endif
    const int result = gbarecomp::run_game(argc, argv, options);
    return result != 0 ? result : complete ? 0 : 1;
}
