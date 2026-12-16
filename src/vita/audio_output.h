#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace vita {

class AudioOutput {
public:
    static constexpr unsigned kRate = 48000;

    ~AudioOutput() { close(); }
    bool open();
    void close();
    void set_enabled(bool value) { enabled_.store(value); }
    bool enabled() const { return running_.load() && enabled_.load(); }
    void push(const std::int16_t* samples, std::size_t count, unsigned rate, int volume);
    void push_stereo(const std::int16_t* samples, std::size_t count, unsigned rate, int volume);
    void reset();
    unsigned underruns() const { return underruns_.load(std::memory_order_relaxed); }
    unsigned dropped() const { return dropped_.load(std::memory_order_relaxed); }
    unsigned depth() const;

private:
    static constexpr unsigned kBlock = 256;
    static constexpr unsigned kCapacity = 2048;
    static int run(unsigned int size, void* args);
    void play();

    using StereoFrame = std::array<std::int16_t, 2>;
    void push_frames(const std::int16_t* samples, std::size_t count, unsigned rate,
                     int volume, unsigned channels);
    std::array<StereoFrame, kCapacity> queue_{};
    std::atomic<unsigned> write_{0};
    std::atomic<unsigned> read_{0};
    std::atomic<unsigned> underruns_{0};
    std::atomic<unsigned> dropped_{0};
    std::atomic<bool> running_{false};
    std::atomic<bool> enabled_{true};
    std::atomic<bool> reset_requested_{false};
    unsigned rate_ = 0;
    unsigned phase_ = 0;
    StereoFrame previous_{};
    int port_ = -1;
    int thread_ = -1;
};

}  // namespace vita
