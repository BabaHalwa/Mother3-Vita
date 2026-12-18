// SPDX-License-Identifier: GPL-2.0-only
#include "diagnostic_log.h"
#include "audio_output.h"

#include <cstdio>
#include <psp2/audioout.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>

namespace gpsp_audio {

bool AudioOutput::open(unsigned source_rate) {
    if (source_rate < 8000 || source_rate > 262144) return false;
    if (port_ >= 0) {
        close();
        if (port_ >= 0) return false;
    }
    port_ = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, block_frames, output_rate,
                               SCE_AUDIO_OUT_MODE_STEREO);
    if (port_ < 0) {
        std::fprintf(stderr, "audio_open=%08x\n", static_cast<unsigned>(port_));
        return false;
    }
    const int gain=SCE_AUDIO_VOLUME_0DB*volume_/100;
    int volume[2]{gain,gain};
    constexpr auto channels = static_cast<SceAudioOutChannelFlag>(
        SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH);
    const int volume_result = sceAudioOutSetVolume(port_, channels, volume);
    const int blocks = sceAudioOutGetConfig(port_, SCE_AUDIO_OUT_CONFIG_TYPE_LEN);
    const int rate = sceAudioOutGetConfig(port_, SCE_AUDIO_OUT_CONFIG_TYPE_FREQ);
    const int mode = sceAudioOutGetConfig(port_, SCE_AUDIO_OUT_CONFIG_TYPE_MODE);
    std::fprintf(stderr, "audio_port=%d config_frames=%d config_hz=%d config_mode=%d "
                 "volume_rc=%08x source_hz=%u prebuffer_frames=%u\n", port_, blocks, rate, mode,
                 static_cast<unsigned>(volume_result), source_rate, startup_frames);
    if ((blocks >= 0 && blocks != int(block_frames)) || (rate >= 0 && rate != int(output_rate)) ||
        (mode >= 0 && mode != SCE_AUDIO_OUT_MODE_STEREO)) {
        close();
        return false;
    }

    ring_.clear();
    tail_={};
    resampler_.start(source_rate);
    resampler_.prepare_fast();
    accelerated_=false;
    source_rate_ = source_rate;
    correction_ = 0;
    filtered_depth_ = startup_frames * 256;
    queued_min_ = capacity;
    queued_max_ = 0;
    paused_.store(false, std::memory_order_relaxed);
    primed_.store(false, std::memory_order_relaxed);
    output_result_.store(0, std::memory_order_relaxed);
    thread_ = sceKernelCreateThread("gpsp-audio", run, 0x10000100, 0x10000, 0, 0, nullptr);
    int started = thread_;
    if (thread_ >= 0) {
        AudioOutput* self = this;
        running_.store(true, std::memory_order_release);
        started = sceKernelStartThread(thread_, sizeof(self), &self);
        if (started >= 0) return true;
        running_.store(false, std::memory_order_release);
        sceKernelDeleteThread(thread_);
        thread_ = -1;
    }
    std::fprintf(stderr, "audio_thread_start=%08x\n", static_cast<unsigned>(started));
    close();
    return false;
}

void AudioOutput::set_volume(unsigned volume) {
    if (volume_==volume) return;
    volume_=volume;
    if (port_<0) return;
    const int gain=SCE_AUDIO_VOLUME_0DB*volume_/100;
    int channels[2]{gain,gain};
    sceAudioOutSetVolume(port_,static_cast<SceAudioOutChannelFlag>(
        SCE_AUDIO_VOLUME_FLAG_L_CH|SCE_AUDIO_VOLUME_FLAG_R_CH),channels);
}

void AudioOutput::close(bool fade) {
    running_.store(false, std::memory_order_release);
    if (thread_ >= 0) {
        sceKernelWaitThreadEnd(thread_, nullptr, nullptr);
        sceKernelDeleteThread(thread_);
        thread_ = -1;
    }
    if (port_ >= 0) {
        if (fade && output_result_.load(std::memory_order_relaxed)>=0)
            device_buffers_.submit([&](Block& block) {
                block.fill({});
                for (unsigned i=0;i<64;++i)
                    for (unsigned channel=0;channel<2;++channel)
                        block[i][channel]=tail_[channel]*int(63-i)/64;
            },[&](const Frame* data) { return sceAudioOutOutput(port_,data); });
        const int drain = device_buffers_.drain([&](const Frame* data) {
            return sceAudioOutOutput(port_, data);
        });
        if (drain < 0) {
            std::fprintf(stderr, "audio_drain=%08x\n", static_cast<unsigned>(drain));
            return;
        }
        const int result = sceAudioOutReleasePort(port_);
        if (result < 0) std::fprintf(stderr, "audio_release=%08x\n", static_cast<unsigned>(result));
        else port_ = -1;
    }
}

void AudioOutput::set_accelerated(double speed) {
    if (!accelerated_) {
        accelerated_underruns_=underruns_.load(std::memory_order_relaxed);
        accelerated_dropped_=dropped_;
    }
    accelerated_=true;
    accelerated_speed_=std::clamp(speed,.5,5.0);
    // Follow RetroArch's speedup approach: measure achieved guest throughput
    // and adjust the SRC ratio, with bounded queue-depth feedback.
    // Reference: RetroArch audio_driver_fastforward_ratio_mult().
    const double error=(int(ring_.depth())-int(startup_frames))/double(startup_frames);
    resampler_.set_speed(std::clamp(accelerated_speed_*(1+std::clamp(error*.08,-.08,.08)),.5,5.0));
}

bool AudioOutput::accelerated_unstable() const {
    return !healthy() || dropped_-accelerated_dropped_>block_frames ||
        underruns_.load(std::memory_order_relaxed)-accelerated_underruns_>=3;
}

int AudioOutput::run(unsigned, void* args) {
    (*static_cast<AudioOutput**>(args))->play();
    return 0;
}

void AudioOutput::play() {
    Frame last{};
    bool primed = false;
    constexpr int fade = 64;
    while (running_.load(std::memory_order_acquire)) {
        if (paused_.load(std::memory_order_acquire)) {
            sceKernelDelayThread(1000);
            continue;
        }
        const bool fade_in = !primed;
        if (fade_in && ring_.depth() < startup_frames) {
            sceKernelDelayThread(1000);
            continue;
        }
        // A successful submission leaves one hardware buffer in flight.
        // Give the producer its remaining playback time before declaring a gap.
        if (primed && ring_.depth() < block_frames) {
            const int remaining = sceAudioOutGetRestSample(port_);
            if (remaining > 0) {
                const auto until = sceKernelGetProcessTimeWide() +
                    std::min(unsigned(remaining), block_frames) * 1000000u / output_rate;
                while (ring_.depth() < block_frames && sceKernelGetProcessTimeWide() + 250 < until &&
                       running_.load(std::memory_order_relaxed) && !paused_.load(std::memory_order_relaxed))
                    sceKernelDelayThread(250);
                if (!running_.load(std::memory_order_acquire) || paused_.load(std::memory_order_acquire)) continue;
                if (ring_.depth() >= block_frames) grace_recovered_.fetch_add(1, std::memory_order_relaxed);
            }
        }
        const int result = device_buffers_.submit([&](Block& block) {
            if (ring_.pop(block)) {
                if (fade_in) {
                    for (int i = 0; i < fade; ++i)
                        for (auto& channel : block[i]) channel = static_cast<std::int16_t>(channel * i / fade);
                    primed_.store(true, std::memory_order_release);
                    primed = true;
                }
                last = block.back();
            } else {
                // Preserve the partial queue and output a full fade to silence while rebuffering.
                underruns_.fetch_add(1, std::memory_order_relaxed);
                block.fill({});
                for (int i = 0; i < fade; ++i)
                    for (unsigned channel = 0; channel < 2; ++channel)
                        block[i][channel] = static_cast<std::int16_t>(last[channel] * (fade - i - 1) / fade);
                primed_.store(false, std::memory_order_release);
                primed = false;
            }
            tail_=block.back();
        }, [&](const Frame* data) { return sceAudioOutOutput(port_, data); });
        output_result_.store(result, std::memory_order_relaxed);
        if (result < 0) {
            std::fprintf(stderr, "audio_output=%08x\n", static_cast<unsigned>(result));
            running_.store(false, std::memory_order_release);
            break;
        }
        submitted_.fetch_add(block_frames, std::memory_order_relaxed);
    }
}

void AudioOutput::push(const std::int16_t* samples, std::size_t count) {
    if (!running_.load(std::memory_order_acquire) || paused_.load(std::memory_order_relaxed)) return;
    input_frames_ += count;
    const unsigned clipped_before = resampler_.clipped();
    ring_.produce([&](auto append) {
        resampler_.push(samples, count, [&](Frame frame) {
            ++resampled_;
            dropped_ += !append(frame);
        });
    });
    clipped_ += resampler_.clipped() - clipped_before;
}

void AudioOutput::end_frame() {
    const auto depth = ring_.depth();
    if (!primed_.load(std::memory_order_acquire)) return;
    queued_min_ = std::min(queued_min_, depth);
    queued_max_ = std::max(queued_max_, depth);
    if (accelerated_) return;
    // Smooth the once-per-GBA-frame queue measurement. One device block of
    // deadband avoids reacting to the worker's block cadence.
    filtered_depth_ += (static_cast<int>(depth) * 256 - filtered_depth_) / 64;
    const int error = filtered_depth_ / 256 - static_cast<int>(startup_frames);
    const int desired = error > int(block_frames) ? (error - int(block_frames)) * 2 :
                       error < -int(block_frames) ? (error + int(block_frames)) * 2 : 0;
    const int target = std::clamp(desired, -correction_limit, correction_limit);
    const int next = correction_ + std::clamp(target - correction_, -25, 25);
    if (next != correction_) {
        correction_ = next;
        resampler_.set_correction(correction_);
    }
}

void AudioOutput::log(diagnostic::Buffer* output) {
    const auto depth = ring_.depth();
    output->print( "audio queued=%u queue_min=%u queue_max=%u primed=%u correction_ppm=%d "
                 "source_hz=%u input_frames=%llu resampled_frames=%llu clipped_samples=%llu "
                 "output_frames=%u underruns=%u grace_recovered=%u dropped_frames=%llu output_rc=%08x\n", depth,
                 queued_min_ == capacity ? depth : queued_min_, queued_max_ == 0 ? depth : queued_max_,
                 unsigned(primed_.load(std::memory_order_relaxed)), correction_, source_rate_,
                 static_cast<unsigned long long>(input_frames_), static_cast<unsigned long long>(resampled_),
                 static_cast<unsigned long long>(clipped_), submitted_.load(std::memory_order_relaxed),
                 underruns_.load(std::memory_order_relaxed), grace_recovered_.load(std::memory_order_relaxed),
                 static_cast<unsigned long long>(dropped_),
                 static_cast<unsigned>(output_result_.load(std::memory_order_relaxed)));
    queued_min_ = capacity;
    queued_max_ = 0;
    if (accelerated_)
        output->print("fast_audio measured_ratio=%.3f output_hz=%u\n",accelerated_speed_,output_rate);
}

void AudioOutput::log(std::FILE* output) {
    char text[1024]; diagnostic::Buffer buffer(text,sizeof text);
    log(&buffer); buffer.finish(); std::fputs(text,output);
}

} // namespace gpsp_audio
