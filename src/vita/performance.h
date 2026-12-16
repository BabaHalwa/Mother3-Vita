#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>

namespace vita {

enum class Phase : unsigned { cpu, bridge, ppu, scale, present, audio, sync, other, count };

struct Performance {
    bool enabled = false;
    bool no_video = false;
    bool no_raster = false;
    bool no_audio = false;
    Phase phase = Phase::other;
    std::uint64_t last = 0;
    std::array<std::uint64_t, static_cast<unsigned>(Phase::count)> usec{};
    unsigned guard_unwinds = 0;
    unsigned depth_unwinds = 0;
    unsigned stack_unwinds = 0;

    void switch_to(Phase next) {
        const auto now = sceKernelGetProcessTimeWide();
        usec[static_cast<unsigned>(phase)] += now - last;
        phase = next;
        last = now;
    }
};

inline Performance perf;

inline void configure_performance() {
    SceIoStat stat{};
    perf.no_raster = sceIoGetstat("ux0:data/mother3/bench-no-raster", &stat) >= 0;
    perf.no_video = perf.no_raster || sceIoGetstat("ux0:data/mother3/bench-no-video", &stat) >= 0;
    perf.no_audio = sceIoGetstat("ux0:data/mother3/bench-no-audio", &stat) >= 0;
    perf.enabled = perf.no_video || perf.no_audio ||
        sceIoGetstat("ux0:data/mother3/perf", &stat) >= 0;
    if (perf.enabled) {
        perf.last = sceKernelGetProcessTimeWide();
        std::fprintf(stderr, "[perf] no_video=%d no_raster=%d no_audio=%d\n",
                     perf.no_video, perf.no_raster, perf.no_audio);
    }
}

class PhaseTimer {
public:
    explicit PhaseTimer(Phase phase) : previous_(perf.phase), active_(perf.enabled) {
        if (active_) perf.switch_to(phase);
    }
    ~PhaseTimer() {
        if (active_) perf.switch_to(previous_);
    }
    PhaseTimer(const PhaseTimer&) = delete;
    PhaseTimer& operator=(const PhaseTimer&) = delete;

private:
    Phase previous_;
    bool active_;
};

inline void log_performance(unsigned frames, std::uint64_t elapsed_us) {
    if (!perf.enabled) return;
    perf.switch_to(perf.phase);
    const auto time = [](Phase phase) {
        return static_cast<unsigned long long>(perf.usec[static_cast<unsigned>(phase)]);
    };
    std::fprintf(stderr, "[perf] frames=%u elapsed_us=%llu cpu_device_us=%llu bridge_us=%llu "
                         "ppu_us=%llu scale_us=%llu present_us=%llu audio_host_us=%llu sync_us=%llu "
                         "other_us=%llu "
                         "guard_unwinds=%u depth_unwinds=%u stack_unwinds=%u\n",
                 frames, static_cast<unsigned long long>(elapsed_us), time(Phase::cpu),
                 time(Phase::bridge), time(Phase::ppu), time(Phase::scale), time(Phase::present),
                 time(Phase::audio), time(Phase::sync), time(Phase::other), perf.guard_unwinds,
                 perf.depth_unwinds, perf.stack_unwinds);
    perf.usec.fill(0);
    perf.guard_unwinds = perf.depth_unwinds = perf.stack_unwinds = 0;
    std::fflush(stderr);
}

inline void check_flash_miss(const std::uint8_t* iwram, const std::uint8_t* rom,
                             std::size_t rom_size, bool thumb, std::uint32_t lr, std::uint32_t sp) {
    static bool checked = false;
    if (checked || !iwram || !rom) return;
    checked = true;
    constexpr unsigned pc = 0x6d80;
    constexpr unsigned rom_base = 0x08000000;
    constexpr struct { unsigned offset, size; } helpers[]{
        {0x911d4, 4}, {0x91218, 0x24}, {0x912d8, 0x30}, {0x9184c, 0x24}
    };
    unsigned matches = 0;
    if (thumb) {
        for (const auto& helper : helpers) {
            if (rom_size < helper.offset + helper.size) continue;
            for (unsigned offset = 0; offset < helper.size; offset += 2) {
                if (std::memcmp(iwram + pc - offset, rom + helper.offset, helper.size) == 0) {
                    ++matches;
                    std::fprintf(stderr, "[ram] pc=03006d80 lr=%08x sp=%08x "
                                         "flash_rom_candidate=%08x matched_bytes=%u\n",
                                 lr, sp, rom_base + helper.offset + offset, helper.size);
                }
            }
        }
    }
    if (!matches) {
        std::fprintf(stderr, "[ram] pc=03006d80 lr=%08x sp=%08x thumb=%d no_flash_template_match\n",
                     lr, sp, thumb);
    }
    std::fflush(stderr);
}

}  // namespace vita
