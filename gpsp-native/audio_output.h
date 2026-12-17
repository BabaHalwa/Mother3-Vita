// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cstdio>

#include "audio_stream.h"

namespace gpsp_audio {

class AudioOutput {
public:
    ~AudioOutput() { close(); }
    bool open(unsigned source_rate);
    void close();
    void pause() { paused_.store(true, std::memory_order_release); }
    void push(const std::int16_t* samples, std::size_t count);
    void end_frame();
    void set_volume(unsigned volume);
    void log(std::FILE* output);

private:
    unsigned volume_=100;
    static int run(unsigned size, void* args);
    void play();

    Ring ring_;
    Resampler resampler_;
    DeviceBuffers device_buffers_;
    std::atomic<bool> running_{false}, paused_{false}, primed_{false};
    std::atomic<unsigned> underruns_{0}, submitted_{0};
    std::atomic<unsigned> grace_recovered_{0};
    std::atomic<int> output_result_{0};
    unsigned source_rate_ = 0;
    unsigned queued_min_ = capacity, queued_max_ = 0;
    std::uint64_t input_frames_ = 0, resampled_ = 0, dropped_ = 0, clipped_ = 0;
    int filtered_depth_ = startup_frames * 256;
    int correction_ = 0;
    int port_ = -1, thread_ = -1;
};

} // namespace gpsp_audio
