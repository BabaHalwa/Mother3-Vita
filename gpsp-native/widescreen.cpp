// SPDX-License-Identifier: GPL-2.0-only
#include "widescreen.h"

#include <algorithm>
#include <array>
#include <cstring>

namespace m3wide {
namespace {

// English v1.3a EWRAM layout. Addresses below are offsets from 0x02000000.
constexpr unsigned camera = 0x1004, layer_info = 0x5c1c, layer_pointers = 0x5c5c;
constexpr unsigned graphics_pointer = 0x9c88, map_number = 0x281e4, scroll_table = 0xb4b0;
constexpr std::uint32_t ram_base = 0x02000000, ram_size = 0x40000;
constexpr unsigned metatile_count = 768;

unsigned word(const std::uint8_t* p) { return p[0] + 256u * p[1]; }
std::uint32_t pointer(const std::uint8_t* p) { return word(p) | (std::uint32_t(word(p + 2)) << 16); }

const std::uint8_t* ram(Memory memory, std::uint32_t address, unsigned bytes) {
    if ((address & 1) || address < ram_base || address - ram_base > ram_size - bytes) return nullptr;
    return memory.ewram + address - ram_base;
}

int wrap(int x, int width) {
    const int remainder = x % width;
    return remainder < 0 ? remainder + width : remainder;
}

int align_scroll(int estimate, int hardware) {
    return estimate + wrap(hardware - estimate + 8, 16) - 8;
}

struct Layer {
    const std::uint8_t* cells = nullptr;
    int columns = 0, rows = 0;
    bool loop_x = false, loop_y = false;
    int world_x = 0, world_y = 0;
    int hofs = 0, vofs = 0;
    unsigned screen = 0, characters = 0, order = 0, mask = 0;
};

// A map cell identifies a 16x16 metatile and palette. Its four 8x8
// entries select a character within the metatile's bank and encode flips.
int text_entry(const Layer& layer, const std::uint8_t* definitions, int x, int y) {
    if (layer.loop_x) x = wrap(x, 16 * layer.columns);
    if (layer.loop_y) y = wrap(y, 16 * layer.rows);
    if (x < 0 || y < 0 || x >= 16 * layer.columns || y >= 16 * layer.rows) return -1;
    const unsigned cell = word(layer.cells + 2 * ((y / 16) * layer.columns + x / 16));
    const unsigned metatile = cell & 1023;
    if (metatile >= metatile_count) return 0;
    const unsigned cell_flips = cell >> 14;
    const unsigned part = ((x / 8 & 1) | ((y / 8 & 1) << 1)) ^ cell_flips;
    const auto* definition = definitions + 8 * metatile;
    if ((definition[2] & (1u << part)) == 0) return 0;
    const unsigned character = definition[4 + part];
    const unsigned flips = cell_flips ^ (character >> 6);
    const unsigned index = (metatile & ~63u) + (character & 63);
    return index | (flips << 10) | ((cell & 0x3c00) << 2);
}

unsigned ring_entry(const Layer& layer, const std::uint8_t* vram, unsigned x, unsigned y) {
    const unsigned column = ((x + layer.hofs) / 8) & 31;
    const unsigned row = ((y + layer.vofs) / 8) & 31;
    return word(vram + layer.screen + 2 * (row * 32 + column));
}

bool matches(const Layer& layer, Memory memory, const std::uint8_t* definitions, bool full, unsigned& drawn) {
    const unsigned stride = full ? 8 : 32;
    for (unsigned y = 0; y < height; y += stride) {
        for (unsigned x = 0; x < native_width; x += stride) {
            const int decoded = text_entry(layer, definitions, layer.world_x + int(x), layer.world_y + int(y));
            if (decoded < 0) return false;
            const unsigned actual = ring_entry(layer, memory.vram, x, y);
            if (unsigned(decoded) != actual) return false;
            drawn += (actual & 1023) != 0;
        }
    }
    return true;
}

Layer background(Memory memory, unsigned index) {
    const unsigned control = memory.io[4 + index];
    Layer bg;
    bg.hofs = memory.io[8 + index * 2] & 511;
    bg.vofs = memory.io[9 + index * 2] & 511;
    bg.screen = ((control >> 8) & 31) * 2048;
    bg.characters = ((control >> 2) & 3) * 16384;
    bg.order = (control & 3) * 4 + index;
    bg.mask = 1u << index;
    return bg;
}

bool bg0_has_text(Memory memory) {
    const auto bg = background(memory, 0);
    for (unsigned y = 0; y < height + 8; y += 8) {
        for (unsigned x = 0; x < native_width + 8; x += 8) {
            const unsigned character = ring_entry(bg, memory.vram, x, y) & 1023;
            const auto* tile = memory.vram + ((bg.characters + 32 * character) & 0xffff);
            if (std::any_of(tile, tile + 32, [](auto byte) { return byte != 0; })) return true;
        }
    }
    return false;
}

bool clipped_object(Memory memory) {
    constexpr int widths[][4]{{8, 16, 32, 64}, {16, 32, 32, 64}, {8, 8, 16, 32}};
    constexpr int heights[][4]{{8, 16, 32, 64}, {8, 8, 16, 32}, {16, 32, 32, 64}};
    for (unsigned i = 0; i < 512; i += 4) {
        const unsigned a = memory.oam[i], b = memory.oam[i + 1];
        const unsigned type = (a >> 8) & 3, shape = a >> 14, size = b >> 14;
        if (type == 2 || shape == 3 || (a & 0xc00) >= 0x800) continue;
        const int raw_x = b & 511, raw_y = a & 255;
        const int x = raw_x >= 256 ? raw_x - 512 : raw_x;
        const int y = raw_y >= 160 ? raw_y - 256 : raw_y;
        const int span = type == 3 ? 2 : 1;
        if (y + heights[shape][size] * span <= 0) continue;
        const int right = x + widths[shape][size] * span;
        if ((x <= 0 && right > 0) || (x < int(native_width) && right >= int(native_width))) return true;
    }
    return false;
}

struct Strip {
    struct Tile { const std::uint8_t* data = nullptr; unsigned palette = 0, x_flip = 0, y_flip = 0; };
    std::array<Tile, 4> tiles{};
    unsigned phase = 0;
    int tile_row = -1;
    unsigned pixel_y = 0;

    bool init(const Layer& layer, Memory memory, const std::uint8_t* definitions, int start, int y) {
        const int world_y = layer.world_y + y;
        pixel_y = static_cast<unsigned>(world_y) & 7;
        const int row = world_y - int(pixel_y);
        if (row == tile_row) return true;
        tile_row = row;
        const int coordinate = layer.world_x + start;
        phase = static_cast<unsigned>(wrap(coordinate, 8));
        const int tile_x = coordinate - int(phase);
        const unsigned count = (phase + margin + 1 + 7) / 8;
        for (unsigned i = 0; i < count; ++i) {
            // Validate the actual range on partial tiles at a map's boundary.
            const int x = std::max(coordinate, tile_x + int(i * 8));
            const int entry = text_entry(layer, definitions, x, world_y);
            if (entry < 0) return false;
            const unsigned address = (layer.characters + 32 * (entry & 1023)) & 0xffff;
            tiles[i] = {memory.vram + address, unsigned(entry >> 12) * 16,
                        (entry & 0x400) ? 7u : 0u, (entry & 0x800) ? 7u : 0u};
        }
        return true;
    }

    unsigned color(unsigned x) const {
        const auto& tile = tiles[(phase + x) / 8];
        const unsigned pixel = ((phase + x) & 7) ^ tile.x_flip;
        const unsigned row = pixel_y ^ tile.y_flip;
        const unsigned index = (tile.data[row * 4 + pixel / 2] >> (4 * (pixel & 1))) & 15;
        return index ? tile.palette + index : 0;
    }
};

std::uint16_t blend565(unsigned front, unsigned back, unsigned a, unsigned b) {
    const auto component = [&](unsigned shift, unsigned mask) {
        const auto sum = ((front >> shift) & mask) * a + ((back >> shift) & mask) * b;
        return std::min(mask, sum >> 4) << shift;
    };
    return static_cast<std::uint16_t>(component(11, 31) | component(5, 63) | component(0, 31));
}

} // namespace

Frame Presentation::compose(bool enabled, const void* pixels, std::size_t pitch, Memory memory) {
    const Frame original{pixels, native_width, pitch};
    if (!enabled) { proven_frames_ = 0; return reject(original, Status::off); }
    const auto fallback = [&](Status reason) { proven_frames_ = 0; return reject(original, reason); };
    if (!pixels || pitch < 2 * native_width || !memory.ewram || !memory.vram || !memory.io ||
        !memory.palette565 || !memory.oam) return fallback(Status::memory);

    const unsigned dispcnt = memory.io[0];
    if ((dispcnt & 0xe087) != 0 || (dispcnt & 0xc00) != 0xc00) return fallback(Status::display);
    const unsigned blend_control = memory.io[0x50 / 2], effect = (blend_control >> 6) & 3;
    if (effect >= 2 && (memory.io[0x54 / 2] & 31)) return fallback(Status::overlay);
    const unsigned alpha = memory.io[0x52 / 2];
    const unsigned a = std::min(16u, alpha & 31), b = std::min(16u, (alpha >> 8) & 31);
    const auto supported = [&](unsigned bg) {
        const unsigned control = memory.io[4 + bg];
        const bool mosaic = (control & 64) && (memory.io[0x4c / 2] & 255);
        return !(control & 0xc080) && !mosaic;
    };
    if ((dispcnt & 0x100) && (!supported(0) || bg0_has_text(memory))) return fallback(Status::overlay);
    if ((dispcnt & 0x1000) && clipped_object(memory)) return reject(original, Status::object);

    const unsigned map = word(memory.ewram + map_number);
    std::array<std::uint32_t, 4> pointers{};
    for (unsigned layer = 0; layer < 3; ++layer) pointers[layer] = pointer(memory.ewram + layer_pointers + 4 * layer);
    pointers[3] = pointer(memory.ewram + graphics_pointer);
    const auto* definitions = ram(memory, pointers[3], metatile_count * 8);
    if (!definitions) return fallback(Status::memory);
    if (map != map_id_ || pointers != map_data_) {
        proven_frames_ = 0;
        map_id_ = map;
        map_data_ = pointers;
    }

    std::array<Layer, 3> layers{};
    unsigned active = 0, drawn = 0;
    const auto* state = memory.ewram + camera;
    const int camera_x = static_cast<std::int16_t>(word(state)), camera_y = static_cast<std::int16_t>(word(state + 2));
    for (unsigned bg = 1; bg <= 3; ++bg) {
        if (!(dispcnt & (0x100u << bg))) continue;
        if (!supported(bg)) return fallback(Status::display);
        const unsigned index = bg - 1;
        auto layer = background(memory, bg);
        const auto* info = memory.ewram + layer_info + 4 * index;
        layer.columns = 16 * (1 + (info[0] & 7));
        layer.rows = 16 * (1 + ((info[0] >> 3) & 7));
        const unsigned bytes = 2 * layer.columns * layer.rows;
        if (pointers[index + 1] > pointers[index] && pointers[index + 1] - pointers[index] < bytes)
            return fallback(Status::map);
        layer.cells = ram(memory, pointers[index], bytes);
        if (!layer.cells) return fallback(Status::map);
        const auto* scroll = memory.ewram + scroll_table + 0x38 * index;
        layer.loop_x = (info[0] >> 6) == 3 || (scroll[0x35] & 16);
        layer.loop_y = (info[1] & 3) == 3 || (scroll[0x35] & 16);
        const int scroll_x = 16 * static_cast<std::int16_t>(word(scroll));
        const int scroll_y = 16 * static_cast<std::int16_t>(word(scroll + 2));
        const bool validate_full = proven_frames_ < 2;
        layer.world_x = align_scroll(scroll_x + (word(scroll + 8) & 15), layer.hofs);
        layer.world_y = align_scroll(scroll_y + (word(scroll + 10) & 15), layer.vofs);
        unsigned matched_tiles = 0;
        if (!matches(layer, memory, definitions, validate_full, matched_tiles)) {
            layer.world_x = align_scroll(camera_x, layer.hofs);
            layer.world_y = align_scroll(camera_y, layer.vofs);
            matched_tiles = 0;
            if (!matches(layer, memory, definitions, validate_full, matched_tiles)) return fallback(Status::tilemap);
        }
        drawn += matched_tiles;
        if ((!layer.loop_x && (layer.world_x < int(margin) ||
              layer.world_x + int(native_width + margin) > 16 * layer.columns)) ||
            (!layer.loop_y && (layer.world_y < 0 || layer.world_y + int(height) > 16 * layer.rows)))
            return fallback(Status::edge);
        auto at = active++;
        while (at && layer.order < layers[at - 1].order) {
            layers[at] = layers[at - 1];
            --at;
        }
        layers[at] = layer;
    }
    if (!drawn || active < 2) return fallback(Status::tilemap);
    if (proven_frames_ < 2 && ++proven_frames_ < 2) return reject(original, Status::tilemap);
    // Cache the 8-pixel character references for each row's two strips. Include
    // the adjacent native pixels to validate the seam against gpSP's output.
    const auto* input = static_cast<const std::uint8_t*>(pixels);
    std::array<std::array<Strip, 3>, 2> cache{};
    bool extra_scenery = false;
    for (unsigned y = 0; y < height; ++y) {
        auto* out = canvas_.data() + y * wide_width;
        const auto* center = input + y * pitch;
        std::memcpy(out + margin, center, 2 * native_width);
        for (unsigned side = 0; side < 2; ++side) {
            auto& strips = cache[side];
            const int start = side ? int(native_width) - 1 : -int(margin);
            for (unsigned i = 0; i < active; ++i)
                if (!strips[i].init(layers[i], memory, definitions, start, int(y))) return fallback(Status::edge);
            for (unsigned x = 0; x <= margin; ++x) {
                unsigned color = 0;
                unsigned front = 0;
                while (front < active) {
                    color = strips[front].color(x);
                    if (color) break;
                    ++front;
                }
                auto rgb565 = memory.palette565[color];
                if (effect == 1 && front < active && (blend_control & layers[front].mask)) {
                    unsigned behind = front + 1, back_color = 0;
                    for (; behind < active; ++behind) {
                        back_color = strips[behind].color(x);
                        if (back_color) break;
                    }
                    const unsigned target = behind < active ? layers[behind].mask : 32;
                    if (blend_control & (target << 8))
                        rgb565 = blend565(rgb565, memory.palette565[back_color], a, b);
                }
                const bool seam = side ? x == 0 : x == margin;
                if (seam) {
                    if (rgb565 != word(center + (side ? 2 * (native_width - 1) : 0)))
                        return reject(original, Status::seam);
                } else {
                    out[side ? margin + native_width + x - 1 : x] = rgb565;
                    extra_scenery |= rgb565 != memory.palette565[0];
                }
            }
        }
    }
    if (!extra_scenery) return reject(original, Status::edge);
    status_ = Status::wide;
    return {canvas_.data(), wide_width, 2 * wide_width};
}

} // namespace m3wide
