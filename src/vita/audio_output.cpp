#include "audio_output.h"

#include <algorithm>
#include <cstdio>

#include <psp2/audioout.h>
#include <psp2/kernel/threadmgr.h>

namespace vita {

bool AudioOutput::open() {
    port_ = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, kBlock, kRate,
                               SCE_AUDIO_OUT_MODE_STEREO);
    if (port_ < 0) {
        std::fprintf(stderr, "audio_open error=%#x\n", static_cast<unsigned>(port_));
        return false;
    }
    int output_volume[2]{SCE_AUDIO_VOLUME_0DB, SCE_AUDIO_VOLUME_0DB};
    constexpr auto channels = static_cast<SceAudioOutChannelFlag>(
        SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH);
    if (sceAudioOutSetVolume(port_, channels, output_volume) < 0) {
        std::fprintf(stderr, "audio output volume initialization failed\n");
    }
    thread_ = sceKernelCreateThread("gba-audio", run, 0x10000100, 0x10000, 0, 0, nullptr);
    if (thread_ >= 0) {
        AudioOutput* self = this;
        running_.store(true);
        if (sceKernelStartThread(thread_, sizeof(self), &self) >= 0) return true;
        running_.store(false);
        sceKernelDeleteThread(thread_);
        thread_ = -1;
    }
    sceAudioOutReleasePort(port_);
    port_ = -1;
    std::fprintf(stderr, "audio worker startup failed\n");
    return false;
}

void AudioOutput::close() {
    running_.store(false);
    if (thread_ >= 0) {
        sceKernelWaitThreadEnd(thread_, nullptr, nullptr);
        sceKernelDeleteThread(thread_);
        thread_ = -1;
    }
    if (port_ >= 0) {
        sceAudioOutReleasePort(port_);
        port_ = -1;
    }
}

unsigned AudioOutput::depth() const {
    return write_.load(std::memory_order_acquire) - read_.load(std::memory_order_relaxed);
}

int AudioOutput::run(unsigned int, void* args) {
    (*static_cast<AudioOutput**>(args))->play();
    return 0;
}

void AudioOutput::play() {
    alignas(64) std::array<std::int16_t, kBlock * 2> block{};
    bool primed = false;
    while (running_.load(std::memory_order_relaxed)) {
        auto read = read_.load(std::memory_order_relaxed);
        const auto write = write_.load(std::memory_order_acquire);
        if (reset_requested_.exchange(false) || !enabled_.load(std::memory_order_relaxed)) {
            read_.store(write, std::memory_order_release);
            primed = false;
            sceKernelDelayThread(1000);
            continue;
        }
        if (!primed && write - read < kBlock * 3) {
            sceKernelDelayThread(1000);
            continue;
        }
        primed = true;
        const auto count = std::min(kBlock, write - read);
        for (unsigned i = 0; i < count; ++i, ++read) {
            const auto& frame = queue_[read % kCapacity];
            block[2 * i] = frame[0];
            block[2 * i + 1] = frame[1];
        }
        if (count < kBlock) {
            underruns_.fetch_add(1, std::memory_order_relaxed);
            std::fill(block.begin() + count * 2, block.end(), 0);
            primed = false;
        }
        read_.store(read, std::memory_order_release);
        const int result = sceAudioOutOutput(port_, block.data());
        if (result < 0) {
            std::fprintf(stderr, "audio_output error=%#x\n", static_cast<unsigned>(result));
            running_.store(false);
            break;
        }
    }
}

void AudioOutput::push(const std::int16_t* samples, std::size_t count, unsigned rate, int volume) {
    push_frames(samples, count, rate, volume, 1);
}

void AudioOutput::push_stereo(const std::int16_t* samples, std::size_t count, unsigned rate, int volume) {
    push_frames(samples, count, rate, volume, 2);
}

void AudioOutput::reset() {
    rate_ = phase_ = 0;
    reset_requested_.store(true);
}

void AudioOutput::push_frames(const std::int16_t* samples, std::size_t count, unsigned rate,
                              int volume, unsigned channels) {
    if (!enabled() || count == 0 || rate < 8000 || rate > 262144) return;
    if (rate_ != rate) {
        rate_ = rate;
        phase_ = 0;
        previous_ = {samples[0], samples[channels - 1]};
    }
    const auto read = read_.load(std::memory_order_acquire);
    auto write = write_.load(std::memory_order_relaxed);
    unsigned dropped = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const auto* input = samples + i * channels;
        const StereoFrame sample{input[0], input[channels - 1]};
        phase_ += kRate;
        while (phase_ >= rate_) {
            phase_ -= rate_;
            const int weight = static_cast<int>(phase_);
            if (write - read < kCapacity) {
                auto& frame = queue_[write % kCapacity];
                for (unsigned channel = 0; channel < frame.size(); ++channel) {
                    const int interpolated = (previous_[channel] * weight +
                        sample[channel] * (static_cast<int>(kRate) - weight)) / static_cast<int>(kRate);
                    frame[channel] = static_cast<std::int16_t>(interpolated * volume / 100);
                }
                ++write;
            } else {
                ++dropped;
            }
        }
        previous_ = sample;
    }
    write_.store(write, std::memory_order_release);
    if (dropped) dropped_.fetch_add(dropped, std::memory_order_relaxed);
}

}  // namespace vita
