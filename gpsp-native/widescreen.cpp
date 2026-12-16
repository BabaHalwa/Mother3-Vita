// SPDX-License-Identifier: GPL-2.0-only
#include "widescreen.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>

extern "C" {
extern std::uint8_t ewram[], iwram[], vram[];
extern std::uint16_t palette_ram_converted[], io_registers[], oam_ram[];
extern std::uint32_t reg[];
int gpsp_wide_enabled = 1;
unsigned gpsp_wide_scanlines = 0, gpsp_wide_render_us = 0;
std::uint16_t gpsp_wide_pixels[160 * 44]{};
}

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

Memory live_memory() { return {ewram, vram, palette_ram_converted, io_registers, oam_ram}; }

bool battle(Memory memory) {
    return (memory.io[0] & 0xc07) == 0xc00 && (memory.io[6] & 0xdf00) == 0x1d00 &&
           (memory.io[7] & 0xdf00) == 0x1c00;
}

enum Warning : unsigned { bad_layout = 1, unsure_map = 2, clipped_map = 4, incomplete = 8, mismatch = 16 };
struct FieldRow {
    Layer layer;
    const std::uint8_t* definitions = nullptr;
    unsigned y = 160;
    unsigned map = 0, address = 0, graphics = 0, control = 0;
};
std::array<FieldRow, 4> rows;
unsigned warnings, interval_warnings, cull_added, ppu_frames;
bool uses_field;
unsigned map_id;
const char* scene = "ppu-tiled";

FieldRow field_row(Memory memory, unsigned bg, unsigned y) {
    FieldRow row{};
    row.y = y;
    if (!bg || (memory.io[0] & 7) || battle(memory)) return row;
    const unsigned control = memory.io[4 + bg];
    if ((control & 0xc080) || ((control & 64) && (memory.io[38] & 255))) return row;
    const unsigned index = bg - 1;
    auto layer = background(memory, bg);
    const auto* info = memory.ewram + layer_info + 4 * index;
    const auto* scroll = memory.ewram + scroll_table + 0x38 * index;
    layer.columns = 16 * (1 + (info[0] & 7));
    layer.rows = 16 * (1 + ((info[0] >> 3) & 7));
    const auto* table = memory.ewram + layer_pointers;
    const auto address = pointer(table + 4 * index);
    const auto next = pointer(index == 2 ? memory.ewram + graphics_pointer : table + 4 * (index + 1));
    const unsigned bytes = 2 * layer.columns * layer.rows;
    layer.cells = ram(memory, address, bytes);
    const auto* definitions = ram(memory, pointer(memory.ewram + graphics_pointer), metatile_count * 8);
    if (!definitions || !layer.cells || (next > address && next - address < bytes)) {
        warnings |= bad_layout;
        return row;
    }
    layer.loop_x = (info[0] >> 6) == 3 || (scroll[0x35] & 16);
    layer.loop_y = (info[1] & 3) == 3 || (scroll[0x35] & 16);
    const auto origin = [&](unsigned axis) {
        return 16 * static_cast<std::int16_t>(word(scroll + 2 * axis)) + (word(scroll + 8 + 2 * axis) & 15);
    };
    layer.world_x = align_scroll(origin(0), layer.hofs);
    layer.world_y = align_scroll(origin(1), layer.vofs);

    // Confirm this is the live map, not EWRAM left over from a different
    // scene. Partial disagreement is logged while matched layers still draw.
    const auto evidence = [&](const Layer& candidate) {
        unsigned exact = 0, nonempty = 0;
        for (unsigned sample_y : {y, (y + 80) % 160}) {
            for (unsigned x = 12; x < native_width; x += 32) {
                const int expected = text_entry(candidate, definitions, candidate.world_x + int(x),
                                                candidate.world_y + int(sample_y));
                const unsigned actual = ring_entry(candidate, memory.vram, x, sample_y);
                if (expected <= 0 && actual == 0) continue;
                ++nonempty;
                exact += expected > 0 && unsigned(expected) == actual;
            }
        }
        return std::array<unsigned, 2>{exact, nonempty};
    };
    auto score = evidence(layer);
    if (score[0] != score[1] || !score[0]) {
        auto by_camera = layer;
        by_camera.world_x = align_scroll(static_cast<std::int16_t>(word(memory.ewram + camera)), layer.hofs);
        by_camera.world_y = align_scroll(static_cast<std::int16_t>(word(memory.ewram + camera + 2)), layer.vofs);
        if (by_camera.world_x != layer.world_x || by_camera.world_y != layer.world_y) {
            const auto other = evidence(by_camera);
            if (other[0] > score[0]) { layer = by_camera; score = other; }
        }
    }
    if (!score[0] || score[0] * 2 < score[1]) {
        if (score[1]) warnings |= unsure_map;
        return row;
    }
    if (score[0] != score[1]) warnings |= mismatch;
    uses_field = true;
    row.layer = layer;
    row.definitions = definitions;
    return row;
}

const std::uint8_t* actor_address(unsigned addr, unsigned bytes) {
    if (addr >= 0x03000000 && addr <= 0x03008000 - bytes && !(addr & 1))
        return iwram + 0x8000 + addr - 0x03000000;
    return ram(live_memory(), addr, bytes);
}

struct VisibilityCall { unsigned call, returned, target, stack; bool visible; };
// These calls are in the sprite submission path reached by draw_sprites.
// Other calls to these overlap helpers also serve gameplay logic.
std::array<VisibilityCall, 2> visibility{{
    {0x08030bd2, 0x08030bd6, 0x08035820, 0, false},
    {0x08030be4, 0x08030be8, 0x080357d0, 0, false},
}};

} // namespace

extern "C" void gpsp_wide_begin() {
    warnings = 0;
    uses_field = false;
    for (auto& row : rows) row.y = height;
}

extern "C" void gpsp_wide_text(unsigned bg, int start, unsigned y, unsigned count, std::uint8_t* output) {
    if (bg >= rows.size() || y >= height || count > margin) return;
    const auto memory = live_memory();
    if (bg < 2 && battle(memory)) {
        std::fill_n(output, count, std::uint8_t{0});
        return;
    }
    auto& row = rows[bg];
    // Recheck the source at each character row and after scanline scroll changes.
    const auto hw = background(memory, bg);
    const unsigned id = word(memory.ewram + map_number);
    const unsigned address = bg ? pointer(memory.ewram + layer_pointers + (bg - 1) * 4) : 0;
    const unsigned graphics = pointer(memory.ewram + graphics_pointer);
    const unsigned control = memory.io[4 + bg];
    const unsigned layout = control | ((memory.io[0] & 7u) << 16) | (unsigned(battle(memory)) << 19);
    if (row.y == height || row.map != id || row.address != address || row.graphics != graphics || row.control != layout ||
        (row.y != y && ((y & 7) == 0 || (row.definitions &&
        (row.layer.hofs != hw.hofs || row.layer.vofs != hw.vofs))))) {
        row = field_row(memory, bg, y);
        row.map = id;
        row.address = address;
        row.graphics = graphics;
        row.control = layout;
    }
    const bool bpp8 = control & 128;
    const unsigned mosaic = (control & 64) ? memory.io[38] & 255 : 0;
    const int mw = 256 << ((control >> 14) & 1), mh = 256 << ((control >> 15) & 1);
    const unsigned vertical = 1 + (mosaic >> 4);
    const int horizontal = 1 + int(mosaic & 15);
    const bool field = row.definitions && !bpp8 && !mosaic;
    int cached_column = -1000000, entry = 0;
    for (unsigned i = 0; i < count; ++i) {
        int x = start + int(i);
        x -= wrap(x, horizontal);
        const int tx = field ? x + row.layer.world_x : ((x + hw.hofs) & (mw - 1));
        const int ty = field ? int(y) + row.layer.world_y : ((int(y - y % vertical) + hw.vofs) & (mh - 1));
        const int column = tx - (tx & 7);
        if (column != cached_column) {
            cached_column = column;
            if (field) {
                entry = text_entry(row.layer, row.definitions, tx, ty);
                if (entry < 0) warnings |= clipped_map;
            } else {
                const unsigned screen = ((tx >> 8) + (ty >> 8) * (mw >> 8)) * 2048u;
                const unsigned tile = 32 * ((ty >> 3) & 31) + ((tx >> 3) & 31);
                entry = word(memory.vram + ((hw.screen + screen + 2 * tile) & 0xffff));
            }
        }
        if (entry < 0) { output[i] = 0; continue; }
        const unsigned col = (tx & 7) ^ ((entry & 0x400) ? 7 : 0);
        const unsigned line = (ty & 7) ^ ((entry & 0x800) ? 7 : 0);
        const unsigned base = hw.characters + (entry & 1023) * (bpp8 ? 64 : 32);
        if (bpp8) output[i] = memory.vram[(base + line * 8 + col) & 0xffff];
        else {
            const unsigned pair = memory.vram[(base + line * 4 + col / 2) & 0xffff];
            const unsigned color = (pair >> (4 * (col & 1))) & 15;
            output[i] = color ? ((entry >> 12) * 16 + color) : 0;
        }
    }
}

extern "C" void gpsp_wide_actor(unsigned pc) {
    if (!gpsp_wide_enabled) return;
    for (auto& entry : visibility) {
        if (pc == entry.returned && entry.stack == reg[13]) {
            if (entry.visible && reg[0] == 0) { reg[0] = 1; ++cull_added; }
            entry.visible = false;
        }
        if (pc != entry.call) continue;
        entry.stack = reg[13];
        entry.visible = false;
        const auto* rectangle = actor_address(reg[0], 8);
        const auto* position = actor_address(reg[1], 4);
        const auto* size = actor_address(reg[2], 4);
        if (!rectangle || !position || !size || word(rectangle + 4) != native_width ||
            word(rectangle + 6) != height || word(size) != 32 || word(size + 2) != 32 ||
            !ram(live_memory(), pointer(ewram + graphics_pointer), 8)) return;
        const int x = static_cast<std::int16_t>(word(rectangle));
        const int y = static_cast<std::int16_t>(word(rectangle + 2));
        const int dx = x - static_cast<std::int16_t>(word(ewram + camera));
        const int dy = y - static_cast<std::int16_t>(word(ewram + camera + 2));
        if (dx < -16 || dx > 16 || dy < -16 || dy > 16) return;
        const int px = static_cast<std::int16_t>(word(position)), py = static_cast<std::int16_t>(word(position + 2));
        if (py < y || py - int(word(size + 2)) > y + int(height)) return;
        const int half = word(size) / 2;
        const auto overlaps = [&](int point) {
            return point + half >= x - int(margin) && point - half <= x + int(native_width + margin);
        };
        entry.visible = overlaps(px);
        if (entry.target == 0x08035820 && (ewram[0x5c11] & 32)) {
            unsigned actor_layer = ewram[0x5c0e] >> 6;
            if (const auto* actor = actor_address(reg[3], 0xcc); actor && (actor[0xcb] & 128))
                actor_layer = (actor[0xbd] >> 5) & 3;
            if (actor_layer < 3) {
                const int width = 256 * (1 + (ewram[layer_info + 4 * actor_layer] & 7));
                entry.visible |= overlaps(px - width) || overlaps(px + width);
            }
        }
    }
}

const char* status_name(Status status) {
    constexpr const char* names[]{"off", "display_mode", "overlay", "invalid_memory", "map_bounds",
                                  "tilemap_mismatch", "map_edge", "clipped_object", "seam_mismatch", "matched"};
    return names[static_cast<unsigned>(status)];
}

const char* mode_name(Mode mode) {
    constexpr const char* names[]{"original", "automatic", "forced"};
    return names[static_cast<unsigned>(mode)];
}

void log_forced(unsigned long long frames, unsigned long long scanline_us, unsigned long long frontend_us) {
    std::fprintf(stderr, "wide scene=%s map=%04x frames=%llu ppu_frames=%u ppu_us_est=%llu compositor_us=%llu actor_admitted=%u",
                 scene, map_id, frames, ppu_frames, scanline_us, frontend_us, cull_added);
    if (interval_warnings & bad_layout) std::fputs(" invalid_map_layout", stderr);
    if (interval_warnings & unsure_map) std::fputs(" unconfirmed_live_map", stderr);
    if (interval_warnings & mismatch) std::fputs(" partial_tilemap_mismatch", stderr);
    if (interval_warnings & clipped_map) std::fputs(" outside_map_bounds", stderr);
    if (interval_warnings & incomplete) std::fputs(" incomplete_scanline_capture", stderr);
    std::fputc('\n', stderr);
    interval_warnings = cull_added = ppu_frames = 0;
}

Frame Presentation::forced(const void* pixels, std::size_t pitch, Memory memory) {
    const bool complete = gpsp_wide_scanlines == height;
    if (!complete) warnings |= incomplete;
    else ++ppu_frames;
    const auto* native = static_cast<const std::uint8_t*>(pixels);
    const auto backdrop = memory.io[0] & 128 ? std::uint16_t{0xffff} : memory.palette565[0];
    for (unsigned y = 0; y < height; ++y) {
        auto* out = canvas_.data() + y * wide_width;
        const auto* strip = gpsp_wide_pixels + y * 2 * margin;
        if (complete) {
            std::memcpy(out, strip, 2 * margin);
            std::memcpy(out + margin + native_width, strip + margin, 2 * margin);
        } else {
            std::fill_n(out, margin, backdrop);
            std::fill_n(out + margin + native_width, margin, backdrop);
        }
        std::memcpy(out + margin, native + y * pitch, 2 * native_width);
    }
    scene = !complete ? "transition" : memory.io[0] & 128 ? "forced-blank" : uses_field ? "field" : battle(memory) ? "battle" :
            memory.io[0] & 0xe000 ? "windowed-ppu" : memory.io[0] & 7 ? "affine-bitmap" : "tiled-ppu";
    map_id = word(memory.ewram + map_number);
    interval_warnings |= warnings;
    return {canvas_.data(), wide_width, 2 * wide_width};
}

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
