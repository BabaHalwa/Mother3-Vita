#pragma once

#include <array>
#include <cstdint>
#include <cstdio>

#include <psp2/kernel/processmgr.h>

namespace vita::cpu_profile {

enum class Path : unsigned {
    cycles, schedule, bus_read, bus_write, waitstates, dma, timers, irq,
    gba_audio, dispatch, yield_check, idle, count
};

struct Bucket {
    std::uint64_t elapsed = 0;
    unsigned samples = 0;
};

inline std::array<Bucket, unsigned(Path::count)> buckets{};
inline std::array<unsigned, 8192> rom_pages{};
inline unsigned clock_pair_us = 0;
inline bool enabled = false;

inline void start() {
    const auto t = sceKernelGetProcessTimeWide();
    for (int i = 0; i < 128; ++i) sceKernelGetProcessTimeWide();
    clock_pair_us = (sceKernelGetProcessTimeWide() - t + 64) / 128;
    enabled = true;
}

template<Path Kind, unsigned Period = 256>
class Sample {
public:
    explicit Sample(std::uint32_t pc = 0) {
        if (--remaining != 0) return;
        random = random * 1664525u + 1013904223u;
        remaining = Period / 2 + (random >> 16) % Period;
        if (!enabled) return;
        if (pc >= 0x08000000 && pc < 0x0a000000) ++rom_pages[(pc - 0x08000000u) >> 12];
        started = sceKernelGetProcessTimeWide();
    }

    ~Sample() {
        if (!started) return;
        const auto delta = sceKernelGetProcessTimeWide() - started;
        auto& bucket = buckets[unsigned(Kind)];
        // Weighted sample sum. The adjusted elapsed time is clamped because
        // the clock has microsecond granularity.
        if (delta > clock_pair_us) bucket.elapsed += (delta - clock_pair_us) * Period;
        ++bucket.samples;
    }

    Sample(const Sample&) = delete;
    Sample& operator=(const Sample&) = delete;

private:
    static inline unsigned remaining = Period;
    static inline std::uint32_t random = 12345u + unsigned(Kind);
    std::uint64_t started = 0;
};

inline void log() {
    static constexpr const char* names[]{"cycles", "schedule", "bus_read", "bus_write",
        "waitstates", "dma", "timers", "irq", "gba_audio", "dispatch", "yield_check", "idle"};
    std::fputs("[cpu-samples] inclusive_est_us(samples)", stderr);
    for (unsigned i = 0; i < buckets.size(); ++i)
        std::fprintf(stderr, " %s=%llu(%u)", names[i],
                     static_cast<unsigned long long>(buckets[i].elapsed), buckets[i].samples);
    std::fputc('\n', stderr);
    std::fputs("[guest-pc-samples] hot_4k_pages", stderr);
    for (int rank = 0; rank < 4; ++rank) {
        unsigned best = 0;
        for (unsigned i = 1; i < rom_pages.size(); ++i)
            if (rom_pages[i] > rom_pages[best]) best = i;
        if (!rom_pages[best]) break;
        std::fprintf(stderr, " %08x=%u", 0x08000000u + best * 4096u, rom_pages[best]);
        rom_pages[best] = 0;
    }
    std::fputc('\n', stderr);
    buckets.fill({});
    rom_pages.fill(0);
}

} // namespace vita::cpu_profile
