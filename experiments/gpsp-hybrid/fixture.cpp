#include "gpsp_bridge.h"
#include "runtime_arm.h"
#include <libretro.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

struct DispatchEntry {
    uint32_t addr;
    uint8_t thumb, resume;
    void (*fn)();
};

extern "C" {
extern const DispatchEntry kDispatchTable[];
extern const unsigned kDispatchTableLen;
ArmCpuState g_cpu{};
RuntimeWaitTable g_runtime_waits{};
unsigned g_runtime_insn_trace = 0;
unsigned g_runtime_trace_enabled = 0;
uint32_t g_runtime_resume_pc = 0;
void (*g_runtime_fn_entry_hook)(uint32_t) = nullptr;
}

namespace {
int budget;
bool native_run;
unsigned native_entries, bus_reads, bus_writes, deadlines, video_frames;
size_t audio_frames;

[[noreturn]] void fail(const char* reason) {
    std::fprintf(stderr, "%s at PC %08x\n", reason, g_cpu.R[15]);
    std::exit(1);
}

void step() {
    const auto pc = g_cpu.R[15];
    const auto end = kDispatchTable + kDispatchTableLen;
    const auto entry = std::lower_bound(kDispatchTable, end, pc,
        [](const DispatchEntry& e, uint32_t address) { return e.addr < address; });
    if (entry == end || entry->addr != pc || entry->thumb || (g_cpu.cpsr & CPSR_T_BIT))
        fail("Synthetic ARM dispatch miss");
    g_runtime_resume_pc = entry->resume ? pc : 0;
    ++native_entries;
    entry->fn();
}

bool environment(unsigned cmd, void* data) {
    switch (cmd) {
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        auto& var = *static_cast<retro_variable*>(data);
        if (!std::strcmp(var.key, "gpsp_bios")) var.value = "builtin";
        else if (!std::strcmp(var.key, "gpsp_boot_mode")) var.value = "game";
        else return false;
        return true;
    }
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        return true;
    default:
        return false;
    }
}

void video(const void* pixels, unsigned width, unsigned height, size_t) {
    if (!pixels || width != 240 || height != 160) fail("Unexpected gpSP video frame");
    ++video_frames;
}
size_t audio(const int16_t*, size_t frames) { audio_frames += frames; return frames; }
void poll() {}
int16_t input(unsigned, unsigned, unsigned, unsigned) { return 0; }
}

extern "C" {
bool runtime_should_yield() { return budget <= 0; }
void runtime_tick(uint32_t cycles) { budget -= static_cast<int>(cycles); }
void runtime_dispatch(uint32_t pc) { g_cpu.R[15] = pc; }
void runtime_idle_backedge(uint32_t) {}
void runtime_insn_fp() {}
void runtime_trace_event(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {}
void runtime_unimplemented_op(const char* op, uint32_t) { fail(op); }
uint32_t runtime_prefetch_stall_delta(uint32_t, uint32_t, uint32_t) { return 0; }
uint32_t runtime_mem_cycles(uint32_t addr, uint32_t width, uint32_t sequential) {
    return bridge_wait(addr >> 24, width == 4, sequential != 0);
}
uint32_t bus_read_u32(uint32_t addr) {
    if (addr != 0x02000000) fail("Unexpected synthetic load address");
    ++bus_reads;
    return bridge_read32(addr);
}
void bus_write_u32(uint32_t addr, uint32_t value) {
    if (addr != 0x02000000 || bridge_write32(addr, value)) fail("Unexpected synthetic store");
    ++bus_writes;
}
void __real_execute_arm(unsigned cycles);
void __wrap_execute_arm(unsigned cycles) {
    if (!native_run) {
        __real_execute_arm(cycles);
        return;
    }
    for (budget = static_cast<int>(cycles);;) {
        bridge_pull(g_cpu.R, &g_cpu.cpsr);
        while (budget > 0) step();
        bridge_push(g_cpu.R, g_cpu.cpsr);
        const auto result = bridge_advance(budget);
        if (result & 0x40000000u) fail("Exception escaped the synthetic guest");
        ++deadlines;
        if (bridge_completed_frame(result)) return;
        budget = static_cast<int>(bridge_next_budget(result));
        if (budget <= 0) fail("gpSP returned an empty deadline");
    }
}
}

int main(int argc, char** argv) {
    if (argc != 2 && !(argc == 3 && !std::strcmp(argv[2], "--reference"))) return 2;
    std::ifstream file(argv[1], std::ios::binary);
    const std::vector<char> rom{std::istreambuf_iterator<char>(file), {}};
    if (rom.size() != 32768) fail("Expected the synthetic fixture ROM");
    retro_set_environment(environment);
    retro_set_video_refresh(video);
    retro_set_audio_sample_batch(audio);
    retro_set_input_poll(poll);
    retro_set_input_state(input);
    retro_init();
    const retro_game_info game{argv[1], rom.data(), rom.size(), nullptr};
    if (!retro_load_game(&game)) fail("gpSP failed to load synthetic ROM");
    for (uint32_t r = 0; r < 16; ++r) {
        // The generated ABI stores wait states excluding the base fetch cycle.
        g_runtime_waits.n16[r] = bridge_wait(r, 0, 0) - 1;
        g_runtime_waits.s16[r] = bridge_wait(r, 0, 1) - 1;
        g_runtime_waits.n32[r] = bridge_wait(r, 1, 0) - 1;
        g_runtime_waits.s32[r] = bridge_wait(r, 1, 1) - 1;
    }
    bridge_start_timer();
    native_run = argc == 2;
    constexpr unsigned frames = 8;
    const auto start = std::chrono::steady_clock::now();
    for (unsigned i = 0; i < frames; ++i) retro_run();
    const auto host_us = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - start).count();
    const auto ticks = bridge_ticks();
    constexpr unsigned frame_cycles = 1232 * 228;
    const auto counter = bridge_read32(0x02000000);
    if (bridge_frames() != frames || video_frames != frames || !audio_frames || !counter ||
        ticks < frames * frame_cycles || ticks > frames * frame_cycles + 64 ||
        !bridge_timer_pending() ||
        (native_run && (!native_entries || !bus_reads || counter != bus_writes)) ||
        (!native_run && (native_entries || deadlines)))
        fail("Unexpected gpSP frame, timer, audio, clock, or native EWRAM result");
    std::printf("%s: frames=%u cycles=%u audio_frames=%u native_entries=%u deadlines=%u EWRAM=%u timer_if=1 host_us=%lld\n",
                native_run ? "AOT" : "gpSP interpreter control", video_frames, ticks,
                static_cast<unsigned>(audio_frames), native_entries, deadlines, counter,
                static_cast<long long>(host_us));
    retro_unload_game();
    retro_deinit();
}
