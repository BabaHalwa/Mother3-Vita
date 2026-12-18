// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace gpsp_audio {

constexpr unsigned output_rate = 48000;
constexpr unsigned block_frames = 256;
constexpr unsigned startup_frames = 2048;
constexpr unsigned capacity = 4096;
constexpr int correction_limit = 1500;

using Frame = std::array<std::int16_t, 2>;
using Block = std::array<Frame, block_frames>;
static_assert(sizeof(Frame) == 2 * sizeof(std::int16_t));
static_assert(sizeof(Block) == 1024);
static_assert(std::atomic<unsigned>::is_always_lock_free);

class DeviceBuffers {
public:
    template<typename Fill, typename Output>
    int submit(Fill fill, Output output) {
        if (error_ < 0) return error_;
        auto& block = slots_[next_].block;
        fill(block);
        needs_drain_ = true;
        const int result = output(block.data());
        // This call retires the previous buffer. The newly submitted one
        // still belongs to the device when the call returns.
        if (result >= 0) next_ ^= 1;
        else error_ = result;
        return result;
    }

    template<typename Output>
    int drain(Output output) {
        if (!needs_drain_) return 0;
        const int result = output(nullptr);
        if (result >= 0) {
            needs_drain_ = false;
            error_ = 0;
        } else {
            error_ = result;
        }
        return result;
    }

private:
    struct alignas(64) Slot { Block block; };
    std::array<Slot, 2> slots_{};
    unsigned next_ = 0;
    int error_ = 0;
    bool needs_drain_ = false;
};

class Ring {
public:
    // Reset only after the consumer has stopped.
    void clear() { read_ = 0; write_ = 0; }

    unsigned depth() const {
        const auto read = read_.load(std::memory_order_acquire);
        return write_.load(std::memory_order_acquire) - read;
    }

    template<typename Produce>
    void produce(Produce make_frames) {
        auto write = write_.load(std::memory_order_relaxed);
        auto read = read_.load(std::memory_order_acquire);
        make_frames([&](Frame frame) {
            if (write - read == capacity) {
                // Publish a full prefix so the consumer can make room.
                write_.store(write, std::memory_order_release);
                read = read_.load(std::memory_order_acquire);
                if (write - read == capacity) return false;
            }
            frames_[write++ & (capacity - 1)] = frame;
            return true;
        });
        write_.store(write, std::memory_order_release);
    }

    bool pop(Block& block) {
        const auto read = read_.load(std::memory_order_relaxed);
        const auto write = write_.load(std::memory_order_acquire);
        if (write - read < block_frames) return false;
        for (unsigned i = 0; i < block_frames; ++i) block[i] = frames_[(read + i) & (capacity - 1)];
        read_.store(read + block_frames, std::memory_order_release);
        return true;
    }

private:
    std::array<Frame, capacity> frames_{};
    std::atomic<unsigned> read_{0}, write_{0};
};

class Resampler {
    static constexpr unsigned taps = 16, phase_bits = 7, phases = 1 << phase_bits;
    using Filter = std::array<std::array<std::int16_t,taps>,phases>;
public:
    void start(unsigned source_rate) {
        build_filter(source_rate,filter_);
        source_rate_=source_rate;
        speed_=1;
        active_filter_=&filter_;
        nominal_step_ = (source_rate * unit + output_rate - 1) / output_rate;
        set_correction(0);
        phase_ = 0;
        head_ = 0;
        seeded_ = false;
        clipped_ = 0;
    }

    void prepare_fast() {
        if (prepared_rate_==source_rate_) return;
        for (unsigned i=0;i<fast_filters_.size();++i)
            build_filter(source_rate_*(.5+i*.25),fast_filters_[i]);
        prepared_rate_=source_rate_;
    }

    void set_speed(double speed) {
        speed_=std::clamp(speed,.5,5.0);
        const auto bank=std::clamp(int(std::ceil((speed_-.5)*4)),0,18);
        active_filter_=&fast_filters_[bank];
        set_correction(0);
    }

private:
    static void build_filter(double source_rate,Filter& filter) {
        constexpr double pi = 3.14159265358979323846;
        const double cutoff = std::min(0.46, 0.44 * output_rate / source_rate);
        for (unsigned phase = 0; phase < phases; ++phase) {
            std::array<double, taps> weights{};
            double sum = 0;
            for (unsigned i = 0; i < taps; ++i) {
                const double x = int(i) - int(taps / 2) + double(phase) / phases;
                const double window = 0.5 + 0.5 * std::cos(pi * x / (taps / 2));
                const double sinc = x == 0 ? 2 * cutoff : std::sin(2 * pi * cutoff * x) / (pi * x);
                sum += (weights[i] = sinc * window);
            }
            int total = 0;
            for (unsigned i = 0; i < taps; ++i) {
                filter[phase][i] = static_cast<std::int16_t>(std::lround(weights[i] * gain / sum));
                total += filter[phase][i];
            }
            filter[phase][taps / 2] += static_cast<std::int16_t>(gain - total);
        }
    }

public:
    void set_correction(int ppm) {
        ppm = std::clamp(ppm, -correction_limit, correction_limit);
        const auto speed_step=static_cast<std::uint64_t>(std::llround(nominal_step_*speed_));
        step_ = (speed_step * (1000000 + ppm) + 999999) / 1000000;
    }

    unsigned clipped() const { return clipped_; }

    template<typename Emit>
    void push(const std::int16_t* samples, std::size_t count, Emit emit) {
        for (std::size_t i = 0; i < count; ++i) {
            const Frame frame{samples[2 * i], samples[2 * i + 1]};
            if (!seeded_) { history_.fill(frame); seeded_ = true; }
            head_ = (head_ - 1) & (taps - 1);
            history_[head_] = frame;
            while (phase_ < unit) {
                const auto& weights = (*active_filter_)[phase_ >> (32 - phase_bits)];
                int left = 0, right = 0;
                for (unsigned tap = 0; tap < taps; ++tap) {
                    const auto& sample = history_[(head_ + tap) & (taps - 1)];
                    left += sample[0] * weights[tap];
                    right += sample[1] * weights[tap];
                }
                emit(Frame{pcm(left), pcm(right)});
                phase_ += step_;
            }
            phase_ -= unit;
        }
    }

private:
    std::int16_t pcm(int value) {
        const int rounded = (value + gain / 2) >> 14;
        const int limited = std::clamp(rounded, -32768, 32767);
        clipped_ += rounded != limited;
        return static_cast<std::int16_t>(limited);
    }

    static constexpr int gain = 1 << 14;
    static constexpr std::uint64_t unit = std::uint64_t{1} << 32;
    Filter filter_{};
    std::array<Filter,19> fast_filters_{};
    const Filter* active_filter_=&filter_;
    unsigned source_rate_=0,prepared_rate_=0;
    double speed_=1;
    std::array<Frame, taps> history_{};
    std::uint64_t nominal_step_ = 0, step_ = 0, phase_ = 0;
    unsigned head_ = 0, clipped_ = 0;
    bool seeded_ = false;
};

} // namespace gpsp_audio
