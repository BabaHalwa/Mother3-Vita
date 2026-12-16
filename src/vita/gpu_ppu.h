#pragma once

#include <cstdint>

namespace vita::gpu_ppu {

inline constexpr unsigned kVertexPoolBytes = 1536 * 1024;
inline std::uint32_t video_write_epoch = 0;
inline unsigned video_write_kinds = 0;

inline void wrote_video(unsigned kind) {
    ++video_write_epoch;
    video_write_kinds |= kind;
}

struct RasterMemory {
    const std::uint8_t* vram;
    const std::uint8_t* oam;
    const std::uint8_t* palette;
};

enum class Line { software, deferred, replay };

bool open();
void close();
Line record(unsigned y, std::uint16_t display, const std::uint8_t* io, RasterMemory memory);
unsigned replay_count();
RasterMemory replay_memory();
const std::uint8_t* replay_io(unsigned y);
void latch();
void log_stats();
bool ready();
void upload();
void draw();

} // namespace vita::gpu_ppu
