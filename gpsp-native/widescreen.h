// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace m3wide {

constexpr unsigned native_width = 240, height = 160, margin = 22;
constexpr unsigned wide_width = native_width + 2 * margin;

struct Frame {
    const void* pixels;
    unsigned width;
    std::size_t pitch;
};

struct Memory {
    const std::uint8_t* ewram;
    const std::uint8_t* vram;
    const std::uint16_t* palette565;
    const std::uint16_t* io;
    const std::uint16_t* oam;
};

enum class Status { off, display, overlay, memory, map, tilemap, edge, object, seam, wide };
enum class Mode { original, automatic, forced };
const char* status_name(Status status);
const char* mode_name(Mode mode);
void log_forced(unsigned long long frames, unsigned long long scanline_us, unsigned long long frontend_us);

extern "C" int gpsp_wide_enabled;
extern "C" unsigned gpsp_wide_scanlines, gpsp_wide_render_us;

class Presentation {
public:
    Frame compose(bool enabled, const void* pixels, std::size_t pitch, Memory memory);
    Frame forced(const void* pixels, std::size_t pitch, Memory memory);
    Status status() const { return status_; }

private:
    Frame reject(Frame original, Status reason) { status_ = reason; return original; }

    std::array<std::uint16_t, wide_width * height> canvas_{};
    Status status_ = Status::off;
    unsigned proven_frames_ = 0;
    unsigned map_id_ = 0xffff;
    std::array<std::uint32_t, 4> map_data_{};
};

} // namespace m3wide
