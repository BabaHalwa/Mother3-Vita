#pragma once

#include "runtime_arm.h"
#include "runtime_stats.h"
#include "runtime_bus_bridge.h"

#include <cstdint>
#include <cstdio>
#include <psp2/kernel/processmgr.h>

namespace vita::modern {

inline std::uint64_t active_start = 0, dispatch_us = 0;
inline std::uint64_t blocks_accepted = 0, batch_slots_accepted = 0;

class CpuTimer {
public:
    CpuTimer() { active_start = sceKernelGetProcessTimeWide(); }
    ~CpuTimer() {
        dispatch_us += sceKernelGetProcessTimeWide() - active_start;
        active_start = 0;
    }
};

inline void report(std::uint64_t now, unsigned underruns, unsigned dropped) {
    static auto last = now;
    static std::uint64_t frames = g_runtime_vblank_starts;
    static std::uint64_t instructions = 0, accepted = 0, slots = 0;
    static GbaStageCounters previous{};
    const auto elapsed = now - last;
    if (elapsed < 2000000) return;
    if (active_start) {
        dispatch_us += now - active_start;
        active_start = now;
    }
    const auto guest = g_runtime_vblank_starts - frames;
    const auto wide = [](auto value) { return static_cast<unsigned long long>(value); };
    std::fprintf(stderr, "[modern-hle] guest_fps=%.3f vblanks=%llu "
        "block_boundaries=%llu blocks_accepted=%llu batch_slots_accepted=%llu "
        "native_guest_insns=%llu runtime_ticks=%llu "
        "cpu_dispatch_wall_us=%llu device_us=%llu ppu_us=%llu bus_calls=%llu "
        "native_swi=%llu native_irq_wait=%llu underruns=%u dropped=%u\n",
        guest * 1000000.0 / elapsed, wide(guest),
        wide(g_gba_stage.block_boundaries - previous.block_boundaries),
        wide(blocks_accepted - accepted),
        wide(batch_slots_accepted - slots),
        wide(g_runtime_compiled_guest_instructions - instructions),
        wide(g_gba_stage.ticks - previous.ticks), wide(dispatch_us),
        wide((g_gba_stage.device_clock - previous.device_clock) / 1000),
        wide((g_gba_stage.scanline_clock - previous.scanline_clock) / 1000),
        wide(g_gba_stage.bus_reads + g_gba_stage.bus_writes -
             previous.bus_reads - previous.bus_writes),
        wide(g_gba_stage.swi_hle - previous.swi_hle),
        wide(g_gba_stage.firmware_hle - previous.firmware_hle), underruns, dropped);
    last = now;
    frames = g_runtime_vblank_starts;
    instructions = g_runtime_compiled_guest_instructions;
    accepted = blocks_accepted;
    slots = batch_slots_accepted;
    previous = g_gba_stage;
    dispatch_us = 0;
    std::fflush(stderr);
}

} // namespace vita::modern
