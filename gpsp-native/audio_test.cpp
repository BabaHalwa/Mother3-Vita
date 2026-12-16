// SPDX-License-Identifier: GPL-2.0-only
#include "audio_stream.h"

#include <cassert>
#include <cstdio>
#include <thread>
#include <vector>

using namespace gpsp_audio;

int main() {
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
