// SPDX-License-Identifier: GPL-2.0-only
#include "audio_stream.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

using namespace gpsp_audio;

namespace {

class AsyncDevice {
public:
    int output(const Frame* buffer) {
        if (!buffer && fail_drain) return -1;
        read(block_frames);
        pending = buffer;
        offset = 0;
        if (!buffer) return 0;
        assert(reinterpret_cast<std::uintptr_t>(buffer) % 64 == 0);
        std::copy_n(buffer, block_frames, snapshot.begin());
        return block_frames;
    }

    void read(unsigned frames) {
        if (!pending) return;
        const auto end = std::min(offset + frames, block_frames);
        for (; offset < end; ++offset) corrupted |= pending[offset] != snapshot[offset];
        if (offset == block_frames) pending = nullptr;
    }

    const Frame* pending = nullptr;
    bool corrupted = false;
    bool fail_drain = false;

private:
    Block snapshot{};
    unsigned offset = 0;
};

void test_device_ownership() {
    // Reproduce v1.01: the device reads a prefix after output returns, then
    // sees the next block's samples when it reads the overwritten tail.
    AsyncDevice legacy;
    alignas(64) Block reused{};
    reused.fill({-801, 802});
    assert(legacy.output(reused.data()) == 256);
    legacy.read(96);
    reused.fill({803, -804});
    legacy.output(reused.data());
    assert(legacy.corrupted);
    legacy.output(nullptr);

    AsyncDevice device;
    DeviceBuffers buffers;
    const auto output = [&](const Frame* data) { return device.output(data); };
    const Frame* slots[2]{};
    for (int period = 0; period < 80; ++period) {
        const Frame stereo{static_cast<std::int16_t>(-1000 - period), static_cast<std::int16_t>(700 + period)};
        assert(buffers.submit([&](Block& block) {
            block.fill(stereo);
            std::int16_t pcm[4]{};
            std::memcpy(pcm, block.data(), sizeof(pcm));
            assert(pcm[0] == stereo[0] && pcm[1] == stereo[1]);
            assert(pcm[2] == stereo[0] && pcm[3] == stereo[1]);
        }, output) == 256);
        if (period < 2) slots[period] = device.pending;
        assert(device.pending == slots[period % 2]);
        assert(period == 0 || slots[0] != slots[1]);
        device.read(96);
        assert(device.pending && !device.corrupted);
    }
    device.fail_drain = true;
    assert(buffers.drain(output) < 0);
    assert(device.pending);
    assert(buffers.submit([](Block&) { assert(false); }, output) < 0);
    device.fail_drain = false;
    assert(buffers.drain(output) == 0);
    assert(!device.pending && !device.corrupted);
    assert(buffers.submit([](Block& block) { block.fill({41, -42}); }, output) == 256);
    assert(buffers.drain(output) == 0);
    assert(!device.pending && !device.corrupted);
    std::puts("Asynchronous audio test passed: early reuse corrupts PCM, ping-pong and drain preserve it");
}

} // namespace

int main() {
    test_device_ownership();
    constexpr unsigned source_rate = 65536;
    constexpr double tau = 6.2831853071795864769;
    std::vector<std::int16_t> signal(2 * source_rate);
    for (unsigned i = 0; i < source_rate; ++i) {
        signal[2 * i] = static_cast<std::int16_t>(24000 * std::sin(tau * 1000 * i / source_rate));
        signal[2 * i + 1] = static_cast<std::int16_t>(20000 * std::sin(tau * 28000 * i / source_rate));
    }
    const auto convert = [&](bool split, int ppm) {
        Resampler resampler;
        resampler.start(source_rate);
        resampler.set_correction(ppm);
        std::vector<Frame> frames;
        constexpr unsigned sizes[]{1024, 73, 1, 1024, 74, 1097, 256};
        for (unsigned offset = 0, batch = 0; offset < source_rate; ++batch) {
            const auto remaining = source_rate - offset;
            const auto count = split ? std::min(remaining, sizes[batch % std::size(sizes)]) : remaining;
            resampler.push(signal.data() + offset * 2, count, [&](Frame frame) { frames.push_back(frame); });
            offset += count;
        }
        return frames;
    };

    const auto continuous = convert(false, 0);
    assert(continuous.size() == 48000);
    assert(continuous == convert(true, 0));
    const auto faster = convert(true, correction_limit);
    const auto slower = convert(true, -correction_limit);
    assert(faster.size() == 47929 && slower.size() == 48073);
    assert(faster == convert(false, correction_limit));
    double power = 0;
    for (unsigned i = 64; i < continuous.size(); ++i) {
        const double phase = double(i) / output_rate - 8.0 / source_rate;
        assert(std::abs(continuous[i][0] - 24000 * std::sin(tau * 1000 * phase)) < 100);
        power += double(continuous[i][1]) * continuous[i][1];
    }
    const double alias_rms = std::sqrt(power / (continuous.size() - 64));
    assert(alias_rms < 450);

    Resampler saturation;
    saturation.start(source_rate);
    std::vector<std::int16_t> edge(1024);
    for (unsigned i = 0; i < edge.size() / 2; ++i) {
        edge[2 * i] = i < 256 ? -32768 : 32767;
        edge[2 * i + 1] = i < 256 ? 32767 : -32768;
    }
    std::vector<Frame> edge_out;
    saturation.push(edge.data(), edge.size() / 2, [&](Frame frame) { edge_out.push_back(frame); });
    assert((edge_out.front() == Frame{-32768, 32767}));
    assert((edge_out.back() == Frame{32767, -32768}));
    assert(saturation.clipped() != 0);

    Ring ring;
    std::array<Frame, block_frames> block{};
    const auto pattern = [](unsigned i) { return Frame{static_cast<std::int16_t>(i % 30000),
                                                       static_cast<std::int16_t>(-int(i % 30000))}; };
    ring.produce([&](auto append) {
        for (unsigned i = 0; i < block_frames - 1; ++i) assert(append(pattern(i)));
    });
    assert(!ring.pop(block));
    std::thread producer([&]() {
        for (unsigned i = block_frames - 1; i < 128 * block_frames;) {
            ring.produce([&](auto append) {
                const unsigned end = std::min(i + 333, 128 * block_frames);
                while (i < end && append(pattern(i))) ++i;
            });
            std::this_thread::yield();
        }
    });
    for (unsigned i = 0; i < 128 * block_frames;) {
        if (!ring.pop(block)) { std::this_thread::yield(); continue; }
        for (const auto& frame : block) assert(frame == pattern(i++));
    }
    producer.join();
    assert(ring.depth() == 0);
    std::printf("Audio tests passed: split batches identical, %zu frames, alias RMS %.1f, "
                "saturation and concurrent stereo wrap verified\n", continuous.size(), alias_rms);
}
