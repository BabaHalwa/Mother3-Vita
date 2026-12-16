#include "raster_worker.h"

#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>

#include <psp2/kernel/cpu.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>

#ifndef MOTHER3_RASTER_WORKER
#define MOTHER3_RASTER_WORKER 1
#endif

namespace vita::raster_worker {
namespace {

constexpr unsigned kRows = 160;
constexpr unsigned kBatch = 8;

struct Snapshot {
    std::array<std::uint8_t, 96 * 1024> vram;
    std::array<std::uint8_t, 1024> oam, palette;
    std::uint64_t version;
};

struct Job {
    Renderer render;
    std::uint8_t* rgb;
    unsigned row, snapshot;
    std::uint16_t display;
    std::array<std::uint8_t, 0x60> regs;
};

struct Worker {
    std::array<Snapshot, 8> snapshots;
    std::array<Job, kRows> jobs;
    std::atomic<unsigned> published{0}, completed{0};
    std::atomic<bool> stopping{false};
    SceUID wake = -1, done = -1, thread = -1;
    unsigned queued = 0, frame_start = 0, copied = 0;
    unsigned rows = 0, snapshot_copies = 0;
    std::atomic<unsigned> rendering_us{0};
    std::uint64_t wait_us = 0;

    ~Worker() {
        if (thread >= 0) sceKernelDeleteThread(thread);
        if (done >= 0) sceKernelDeleteSema(done);
        if (wake >= 0) sceKernelDeleteSema(wake);
    }

    void publish() {
        if (published.load(std::memory_order_relaxed) == queued) return;
        published.store(queued, std::memory_order_release);
        // A full semaphore means a wakeup is already pending.
        sceKernelSignalSema(wake, 1);
    }
};

std::unique_ptr<Worker> worker;

int run(unsigned, void* argument) {
    auto& w = **static_cast<Worker**>(argument);
    for (;;) {
        sceKernelWaitSema(w.wake, 1, nullptr);
        if (w.stopping.load(std::memory_order_acquire)) return 0;
        const unsigned first = w.completed.load(std::memory_order_relaxed);
        const unsigned end = w.published.load(std::memory_order_acquire);
        if (first == end) continue;
        const auto start = sceKernelGetProcessTimeWide();
        for (unsigned i = first; i != end; ++i) {
            const auto& job = w.jobs[i % kRows];
            const auto& mem = w.snapshots[job.snapshot];
            job.render(job.rgb, job.row, job.display, job.regs.data(),
                       {mem.vram.data(), mem.oam.data(), mem.palette.data()});
        }
        w.rendering_us.fetch_add(static_cast<unsigned>(sceKernelGetProcessTimeWide() - start),
                                 std::memory_order_relaxed);
        w.completed.store(end, std::memory_order_release);
        sceKernelSignalSema(w.done, 1);
    }
}

} // namespace

bool open() {
    if constexpr (!MOTHER3_RASTER_WORKER) return false;
    auto next = std::unique_ptr<Worker>(new (std::nothrow) Worker);
    if (!next) return false;
    next->wake = sceKernelCreateSema("gba-raster-wake", 0, 0, 1, nullptr);
    next->done = sceKernelCreateSema("gba-raster-done", 0, 0, 1, nullptr);
    if (next->wake < 0 || next->done < 0) return false;
    next->thread = sceKernelCreateThread("gba-raster", run, 0x10000100, 128 * 1024,
                                        0, SCE_KERNEL_CPU_MASK_USER_ALL, nullptr);
    if (next->thread < 0) return false;
    Worker* arg = next.get();
    if (sceKernelStartThread(next->thread, sizeof(arg), &arg) < 0) return false;
    worker = std::move(next);
    return true;
}

void finish() {
    if (!worker || !worker->queued) return;
    auto& w = *worker;
    w.publish();
    if (w.completed.load(std::memory_order_acquire) == w.queued) return;
    const auto start = sceKernelGetProcessTimeWide();
    while (w.completed.load(std::memory_order_acquire) != w.queued)
        sceKernelWaitSema(w.done, 1, nullptr);
    w.wait_us += sceKernelGetProcessTimeWide() - start;
}

void begin_frame() {
    if (!worker) return;
    finish();
    auto& w = *worker;
    // Producer and consumer have completed the previous frame. No snapshot
    // storage is changed while the consumer owns any job from that frame.
    w.frame_start = w.queued;
    w.copied = 0;
}

bool submit(Renderer render, std::uint8_t* rgb, unsigned row, std::uint16_t display,
            const std::uint8_t* regs, gpu_ppu::RasterMemory memory, std::uint64_t version) {
    if (!worker || row >= kRows || worker->queued - worker->frame_start == kRows) return false;
    auto& w = *worker;
    if (!w.copied || w.snapshots[w.copied - 1].version != version) {
        if (w.copied == w.snapshots.size()) return false;
        auto& snapshot = w.snapshots[w.copied++];
        std::memcpy(snapshot.vram.data(), memory.vram, snapshot.vram.size());
        std::memcpy(snapshot.oam.data(), memory.oam, snapshot.oam.size());
        std::memcpy(snapshot.palette.data(), memory.palette, snapshot.palette.size());
        snapshot.version = version;
        ++w.snapshot_copies;
    }
    auto& job = w.jobs[w.queued++ % kRows];
    job.render = render;
    job.rgb = rgb;
    job.row = row;
    job.snapshot = w.copied - 1;
    job.display = display;
    std::memcpy(job.regs.data(), regs, job.regs.size());
    ++w.rows;
    if ((w.queued - w.frame_start) % kBatch == 0) w.publish();
    return true;
}

void log_stats() {
    if (!worker) return;
    // Called after the VBlank join, before the producer can enqueue more work.
    auto& w = *worker;
    const unsigned rendering_us = w.rendering_us.exchange(0, std::memory_order_relaxed);
    std::fprintf(stderr, "[raster-worker] rows=%u snapshots=%u worker_us=%u wait_us=%llu\n",
                 w.rows, w.snapshot_copies, rendering_us,
                 static_cast<unsigned long long>(w.wait_us));
    w.rows = w.snapshot_copies = 0;
    w.wait_us = 0;
}

void close() {
    if (!worker) return;
    finish();
    worker->stopping.store(true, std::memory_order_release);
    sceKernelSignalSema(worker->wake, 1);
    sceKernelWaitThreadEnd(worker->thread, nullptr, nullptr);
    worker.reset();
}

} // namespace vita::raster_worker
