#pragma once

#include "gpu_ppu.h"

namespace vita::raster_worker {

using Renderer = void (*)(std::uint8_t*, unsigned, std::uint16_t, const std::uint8_t*,
                          gpu_ppu::RasterMemory);

bool open();
void close();
void begin_frame();
bool submit(Renderer render, std::uint8_t* rgb, unsigned row, std::uint16_t display,
            const std::uint8_t* regs, gpu_ppu::RasterMemory memory, std::uint64_t version);
void finish();
void log_stats();

} // namespace vita::raster_worker
