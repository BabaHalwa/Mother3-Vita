// SPDX-License-Identifier: GPL-2.0-only
#include "diagnostic_log.h"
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
int gpsp_wide_profile = 0;
int gpsp_wide_allow_actors = 1;
int gpsp_wide_measure = 0;
unsigned gpsp_wide_scanlines = 0, gpsp_wide_render_us = 0;
unsigned gpsp_wide_jit_sites = 0;
std::uint16_t gpsp_wide_pixels[160 * 44]{};
}

namespace m3wide {
namespace {

// English v1.3a EWRAM layout. Addresses below are offsets from 0x02000000.
constexpr unsigned camera = 0x1004, layer_info = 0x5c1c, layer_pointers = 0x5c5c;
constexpr unsigned graphics_pointer = 0x9c88, map_number = 0xc3ac, scroll_table = 0xb4b0;
constexpr unsigned game_mode = 0x5c00, bg_dirty = 0x18cb8;
constexpr unsigned engine_mode = 0x4848, menu_route = 0x4100, overworld_exit = 0x51e4;
constexpr unsigned map_scroll_flags = 0x5c11;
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
    return estimate + int(unsigned(hardware - estimate + 8) & 15) - 8;
}

struct Layer {
    const std::uint8_t* cells = nullptr;
    int columns = 0, rows = 0;
    bool loop_x = false, loop_y = false;
    int world_x = 0, world_y = 0;
    int repeat_x = 0, repeat_y = 0;
    bool independent_x = false, independent_y = false;
    int hofs = 0, vofs = 0;
    unsigned screen = 0, characters = 0, order = 0, mask = 0;
};

// A map cell identifies a 16x16 metatile and palette. Its four 8x8
// entries select a character within the metatile's bank and encode flips.
int text_entry(const Layer& layer, const std::uint8_t* definitions, int x, int y) {
    // Independently scrolled axes reuse the streamer's preloaded 32-tile
    // pattern, rather than advancing through unstreamed decompressed cells.
    if (layer.independent_x) x = layer.repeat_x + wrap(x - layer.repeat_x, 256);
    if (layer.independent_y) y = layer.repeat_y + wrap(y - layer.repeat_y, 256);
    if (layer.loop_x && (x < 0 || x >= 16 * layer.columns)) x = wrap(x, 16 * layer.columns);
    if (layer.loop_y && (y < 0 || y >= 16 * layer.rows)) y = wrap(y, 16 * layer.rows);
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

bool field_tilemaps(Memory memory) {
    return (memory.io[0] & 7) == 0 && ((memory.io[6] >> 8) & 31) == 14 &&
           ((memory.io[7] >> 8) & 31) == 15;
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

bool battle_text_layout(Memory memory) {
    return !(memory.io[0] & 7) && (memory.io[6] & 0xdf00) == 0x1d00 &&
           (memory.io[7] & 0xdf00) == 0x1c00;
}

bool battle(Memory memory) {
    return (memory.io[0] & 0xc00) == 0xc00 && battle_text_layout(memory);
}

bool battle_engine(Memory memory) {
    // The top-level dispatcher owns the entire init_battle call, including
    // battle text/effects that leave the overworld's mode byte unchanged.
    return memory.ewram[engine_mode] == 8;
}

// v1.3a normal contacts publish MODE_ENCOUNTER / effect 5 before the exit
// request; script command 8C instead requests a type-1 battle from MODE_SCRIPT.
// The overworld stays inside dispatcher 5 after returning from battle. Mode
// 8 is a new encounter there too; mode 9 with battle tilemaps is only return.
bool encounter_entry(Memory memory) {
    const unsigned engine = memory.ewram[engine_mode];
    if (engine < 2 || engine > 7) return false;
    const unsigned mode = memory.ewram[game_mode];
    const bool exiting = memory.ewram[overworld_exit] == 1;
    return (memory.ewram[0x47e0] == 0 && word(memory.ewram + 0xb55c) == 5 &&
            (mode == 8 || (mode == 9 && exiting && !battle_text_layout(memory)))) ||
           (memory.ewram[0x47e0] == 1 && mode == 1 && exiting &&
            (memory.ewram[game_mode + 0x9d14] & 1));
}

struct EncounterScanout {
    bool entry = false, affected = false;
    unsigned first = height, battle_rows = 0;
} encounter_scanout;

void observe_encounter_scanline() {
    const Memory memory{ewram, vram, palette_ram_converted, io_registers, oam_ram};
    const unsigned y = memory.io[3];
    if (y >= height) return;
    if (encounter_entry(memory)) {
        encounter_scanout.entry = true;
        // BG0 is already enabled during anticipation, before BLDCNT becomes
        // 1e41. Never wait for that later palette/blending phase to mask it.
        if (memory.io[0] & 0x100) {
            encounter_scanout.affected = true;
            encounter_scanout.first = std::min(encounter_scanout.first, y);
        }
    }
    if (battle_engine(memory) && battle(memory) && !(memory.io[0] & 128))
        ++encounter_scanout.battle_rows;
}

enum Warning : unsigned { bad_layout = 1, unsure_map = 2, clipped_map = 4, incomplete = 8, mismatch = 16 };
struct FieldRow {
    Layer layer;
    Layer hardware;
    const std::uint8_t* definitions = nullptr;
    unsigned y = 160;
    unsigned map = 0, address = 0, graphics = 0, control = 0;
    unsigned seen_y = 160;
    int stream_left = 0, stream_top = 0;
    unsigned origin = 0, fine = 0, flags = 0, dirty = 0, epoch = 0;
};
std::array<FieldRow, 4> rows;
unsigned warnings, interval_warnings, ppu_frames;
struct ActorCounts { unsigned plain, looping, rejected, admitted; } actors{};
bool uses_field, centered_ui;
unsigned validated_fields;
unsigned empty_pending_fields;
bool signal_camera_snap;
unsigned sky_reveal;
std::array<std::uint8_t, wide_width> sky_coordinates{};
bool scripted_cue, camera_snap, mixed_room_frame;
unsigned room_epoch, frame_epoch, frame_room;
unsigned map_id;
const char* scene = "ppu-tiled";

FieldRow field_row(Memory memory, unsigned bg, unsigned y, const FieldRow* preceding = nullptr) {
    FieldRow row{};
    row.y = y;
    if (!bg || (memory.io[0] & 7) || battle(memory) || mixed_room_frame) return row;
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
    // The native streamer also honours the map-wide wrap flags. Chapter 6's
    // field uses horizontal wrap even though none of its layer modes is 3.
    layer.loop_x = (memory.ewram[map_scroll_flags] & 32) || (info[0] >> 6) == 3 || (scroll[0x35] & 16);
    layer.loop_y = (memory.ewram[map_scroll_flags] & 16) || (info[1] & 3) == 3 || (scroll[0x35] & 16);
    layer.independent_x = scroll[0x35] & 2;
    layer.independent_y = scroll[0x35] & 4;
    layer.repeat_x = 16 * static_cast<std::int16_t>(word(scroll));
    layer.repeat_y = 16 * static_cast<std::int16_t>(word(scroll + 2));
    const auto origin = [&](unsigned axis) {
        return 16 * static_cast<std::int16_t>(word(scroll + 2 * axis)) + (word(scroll + 8 + 2 * axis) & 15);
    };
    layer.world_x = layer.independent_x ? layer.repeat_x + layer.hofs : align_scroll(origin(0), layer.hofs);
    layer.world_y = layer.independent_y ? layer.repeat_y + layer.vofs : align_scroll(origin(1), layer.vofs);

    // Validate every tile intersecting the native viewport, including partial
    // edge tiles. Sparse samples missed corruption in cloud/foreground rows.
    const auto evidence = [&](const Layer& candidate) {
        unsigned exact = 0, nonempty = 0;
        for (unsigned sample_y = 0; sample_y < height;
             sample_y += 8 - (unsigned(candidate.world_y + sample_y) & 7)) {
            for (unsigned x = 0; x < native_width;
                 x += 8 - (unsigned(candidate.world_x + x) & 7)) {
                const int expected = text_entry(candidate, definitions, candidate.world_x + int(x),
                                                candidate.world_y + int(sample_y));
                const unsigned actual = ring_entry(candidate, memory.vram, x, sample_y);
                // A partially visible edge tile can be patched live by the
                // game's scenery compositor. Preserve that existing seam
                // override only with the same stream-coordinate proof used
                // for margin sampling; interior disagreements still reject.
                const int tile_left = int(x) - int((x + candidate.hofs) & 7);
                const int wx = candidate.world_x + int(x), wy = candidate.world_y + int(sample_y);
                const bool edge = tile_left < 0 || tile_left + 8 > int(native_width);
                const bool tagged = wx >= candidate.repeat_x && wx < candidate.repeat_x + 256 &&
                    wy >= candidate.repeat_y && wy < candidate.repeat_y + 176 &&
                    wx - candidate.repeat_x == int((x + candidate.hofs) & 255) &&
                    wy - candidate.repeat_y == int((sample_y + candidate.vofs) & 255);
                if (edge && tagged && expected >= 0 && unsigned(expected) != actual) continue;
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
        if (!layer.independent_x) by_camera.world_x = align_scroll(static_cast<std::int16_t>(word(memory.ewram + camera)), layer.hofs);
        if (!layer.independent_y) by_camera.world_y = align_scroll(static_cast<std::int16_t>(word(memory.ewram + camera + 2)), layer.vofs);
        // Repeated cliff or floor tiles can score well at an unrelated
        // camera origin. The layer streamer owns the coarse world position.
        const int dx = by_camera.world_x - layer.world_x, dy = by_camera.world_y - layer.world_y;
        if ((dx || dy) && dx >= -16 && dx <= 16 && dy >= -16 && dy <= 16) {
            const auto other = evidence(by_camera);
            if (other[0] > score[0]) { layer = by_camera; score = other; }
        }
    }
    // A foreground made of sparse scenery can be entirely empty on-screen.
    // Accept its streamed origin when the live field layout and graphics map
    // agree. Requiring a visible feature delays drawing it until it enters
    // the original viewport.
    const unsigned dirty = word(memory.ewram + bg_dirty + 2 * bg);
    const auto scroll_delta = [](int live, int anchor) { return int(unsigned(live - anchor + 256) & 511) - 256; };
    // Carry a coordinate proof, not rendered pixels, across the streamer's
    // mid-scanout coarse/fine update. The complete logical map, definitions,
    // room epoch and hardware projection must still describe the same source.
    const bool continuous_origin = preceding && preceding->y < height && preceding->definitions == definitions &&
        preceding->map == frame_room && preceding->epoch == room_epoch &&
        preceding->address == address && preceding->graphics == pointer(memory.ewram + graphics_pointer) &&
        (preceding->control & 0xffff) == control && preceding->layer.cells == layer.cells &&
        preceding->layer.columns == layer.columns && preceding->layer.rows == layer.rows &&
        preceding->layer.loop_x == layer.loop_x && preceding->layer.loop_y == layer.loop_y &&
        preceding->layer.independent_x == layer.independent_x && preceding->layer.independent_y == layer.independent_y &&
        preceding->layer.world_x + scroll_delta(layer.hofs, preceding->layer.hofs) == layer.world_x &&
        preceding->layer.world_y + scroll_delta(layer.vofs, preceding->layer.vofs) == layer.world_y;
    // The streamer can set dirty=1 during visible scanlines while crossing a
    // metatile boundary. Without an existing coordinate proof, require current
    // logical data to prove the viewport AND margins empty, with a metatile
    // guard on both sides of a possible carry. Neither path reuses pixels.
    const auto pending_empty = [&] {
        if (score[1] || dirty != 1) return false;
        if (std::any_of(memory.vram + layer.characters, memory.vram + layer.characters + 32,
                        [](auto value) { return value != 0; })) return false;
        constexpr int guard = 16;
        const int first_x = layer.world_x - int(margin) - guard;
        const int last_x = layer.world_x + int(native_width + margin) + guard;
        const int first_y = layer.world_y - guard, last_y = layer.world_y + int(height) + guard;
        for (int y = first_y; y < last_y; y += 8 - (unsigned(y) & 7))
            for (int x = first_x; x < last_x; x += 8 - (unsigned(x) & 7))
                if (text_entry(layer, definitions, x, y) > 0) return false;
        return true;
    };
    const bool empty_field_layout = !score[1] && field_tilemaps(memory) &&
        word(memory.ewram + map_number) == frame_room &&
        ((control >> 8) & 31) == 12 + bg && (scroll[0x35] & 1);
    const bool safe_pending = empty_field_layout && dirty == 1 && (continuous_origin || pending_empty());
    const bool empty_field = empty_field_layout && (!dirty || safe_pending);
    if (safe_pending) empty_pending_fields |= 1u << bg;
    if (!empty_field && (!score[0] || score[0] != score[1])) {
        if (score[1]) warnings |= unsure_map | mismatch;
        return row;
    }
    if (score[0] != score[1]) warnings |= mismatch;
    uses_field = true;
    validated_fields |= 1u << bg;
    row.layer = layer;
    row.definitions = definitions;
    row.stream_left = 16 * static_cast<std::int16_t>(word(scroll));
    row.stream_top = 16 * static_cast<std::int16_t>(word(scroll + 2));
    return row;
}

const std::uint8_t* actor_address(unsigned addr, unsigned bytes) {
    if (addr >= 0x03000000 && addr <= 0x03008000 - bytes && !(addr & 1))
        return iwram + 0x8000 + addr - 0x03000000;
    return ram(live_memory(), addr, bytes);
}

struct VisibilityCall { unsigned returned = 0, stack = 0; bool visible = false; };
VisibilityCall pending;
unsigned sprite_scope_stack;

bool has_pc(unsigned value, std::initializer_list<unsigned> list) {
    return std::find(list.begin(), list.end(), value) != list.end();
}

bool dedicated_ui(Memory memory) {
    const unsigned display = memory.io[0];
    const auto screen = [&](unsigned bg) { return (memory.io[4 + bg] >> 8) & 31; };
    // Naming and the full-screen menu renderer use the high text screenblocks;
    // field dialogue keeps the field (13-15) or battle (28-29) backgrounds.
    if ((display & 0xc07) != 0xc00 || screen(2) != 30 || screen(3) != 31 ||
        battle_engine(memory) || battle(memory)) return false;
    const unsigned menu = memory.ewram[0x1a288];  // gSomeBlend.currentMenu, v1.3a
    return menu <= 0x12 || (!pointer(memory.ewram + graphics_pointer) && screen(1) == 29);
}

} // namespace

extern "C" void gpsp_wide_begin() {
    encounter_scanout = {};
    warnings = 0;
    uses_field = false;
    validated_fields = 0;
    empty_pending_fields = 0;
    const auto memory = live_memory();
    centered_ui = dedicated_ui(memory);
    frame_epoch = room_epoch;
    frame_room = word(memory.ewram + map_number);
    mixed_room_frame = memory.ewram[game_mode] == 7;
    for (auto& row : rows) row.seen_y = row.y = height;
}

extern "C" bool gpsp_wide_center_ui() {
    // Existing per-scanline callback, before any layer/window dispatch. This
    // observes scanout only; all PPU sampling/compositing remains v2.1.1.
    observe_encounter_scanline();
    return centered_ui;
}

extern "C" bool gpsp_wide_party_hud_object(unsigned attr0,unsigned attr2) {
    // The status digits occupy OBJ 14C00..157FF/palette 14, and names
    // 15800..15FFF/palette 15. Keep their native clipping, including names
    // whose last glyph is deliberately positioned beyond x=239.
    if(!gpsp_wide_profile || ewram[engine_mode]<2 || ewram[engine_mode]>7 ||
       (!(ewram[0x195e2]&2) && word(vram+0x6000)!=0xd2c0) || (io_registers[4]&0xff8c)!=0x0c08 ||
       (io_registers[0]&7) || (attr0&0x2000))return false;
    const unsigned tile=attr2&1023,palette=attr2>>12;
    return (palette==14 && tile>=0x260 && tile<0x2c0) ||
           (palette==15 && tile>=0x2c0 && tile<0x300);
}

static bool sunflower_sky_layout() {
    const auto memory = live_memory();
    const auto* scroll = ewram + scroll_table + 2 * 0x38;
    const auto* info = ewram + layer_info + 8;
    // English v1.3a map 0044: bounded, independently distorted sky. Neither
    // BG3 identity nor horizontal independence alone authorizes expansion.
    if (word(ewram + map_number) != 0x44 || ewram[engine_mode] != 3 ||
        (memory.io[0] & 0x887) != 0x800 || memory.io[7] != 0x0f43 ||
        !field_tilemaps(memory) || word(info) != 0x084a ||
        (scroll[0x35] & 7) != 3 || (memory.io[38] & 255)) return false;
    const auto* cells = ram(memory, pointer(ewram + layer_pointers + 8), 48 * 32 * 2);
    if (!cells || !ram(memory, pointer(ewram + graphics_pointer), metatile_count * 8) ||
        word(cells) != 0x09c5 || word(cells + 2 * 22 * 48) != 0x0a00 ||
        word(cells + 32) != 0x0300) return false;
    return true;
}

void set_sky_reveal(float reveal) {
    if (!(reveal >= 0) || !sunflower_sky_layout()) reveal = 0;
    const unsigned amount = unsigned(std::min(reveal, 1.f) * 256.f + .5f);
    if (amount == sky_reveal) return;
    sky_reveal = amount;
    const int extra = 2 * margin * amount, span = native_width * 256 + extra;
    for (unsigned i = 0; i < wide_width; ++i) {
        const int x = int(i) - int(margin);
        // Nearest pixel centres, symmetrically expanding around X=119.5.
        const int numerator = (x * 256 + extra / 2 + 128) * int(native_width);
        sky_coordinates[i] = std::max(0, std::min(int(native_width) - 1, numerator / span));
    }
}

extern "C" unsigned gpsp_wide_sky_x(int x) {
    return sky_coordinates[std::max(0, std::min(int(wide_width) - 1, x + int(margin)))];
}

extern "C" const std::uint8_t* gpsp_wide_sky_coordinates() { return sky_coordinates.data(); }

extern "C" bool gpsp_wide_sky(unsigned bg) {
    if (bg != 3 || !sky_reveal || !gpsp_wide_enabled || !sunflower_sky_layout()) return false;
    uses_field = true;
    validated_fields |= 8;
    return true;
}

extern "C" void gpsp_wide_text(unsigned bg, int start, unsigned y, unsigned count, std::uint8_t* output) {
    if (bg >= rows.size() || y >= height || count > margin) return;
    const auto memory = live_memory();
    if (gpsp_wide_sky(bg)) {
        const auto hw = background(memory, bg);
        unsigned previous = ~0u, entry = 0, base = 0;
        for (unsigned i = 0; i < count; ++i) {
            const unsigned x = (gpsp_wide_sky_x(start + int(i)) + hw.hofs) & 255;
            const unsigned ty = (y + hw.vofs) & 255;
            const unsigned tile = (ty / 8) * 32 + x / 8;
            if (tile != previous) {
                previous = tile;
                entry = word(memory.vram + hw.screen + 2 * tile);
                const unsigned line = (ty & 7) ^ (entry & 0x800 ? 7 : 0);
                base = (hw.characters + (entry & 1023) * 32 + line * 4) & 0xffff;
            }
            const unsigned pixel = (x & 7) ^ (entry & 0x400 ? 7 : 0);
            const unsigned color = (memory.vram[base + pixel / 2] >> (4 * (pixel & 1))) & 15;
            output[i] = color ? (entry >> 12) * 16 + color : 0;
        }
        return;
    }
    if (bg < 2 && battle_text_layout(memory) &&
        (battle_engine(memory) || (memory.io[0] & 0xc00) == 0xc00)) {
        std::fill_n(output, count, std::uint8_t{0});
        return;
    }
    auto& row = rows[bg];
    const unsigned control = memory.io[4 + bg];
    if (row.seen_y != y) {
        const unsigned id = word(memory.ewram + map_number);
        mixed_room_frame |= id != frame_room || room_epoch != frame_epoch;
        const auto* scroll = memory.ewram + scroll_table + 0x38 * (bg ? bg - 1 : 0);
        const unsigned origin = pointer(scroll);
        const unsigned fine = pointer(scroll + 8);
        const unsigned flags = bg ? word(memory.ewram + layer_info + 4 * (bg - 1)) |
            (unsigned(scroll[0x35]) << 16) | (unsigned(memory.ewram[map_scroll_flags]) << 24) : 0;
        const unsigned address = bg ? pointer(memory.ewram + layer_pointers + (bg - 1) * 4) : 0;
        const unsigned graphics = pointer(memory.ewram + graphics_pointer);
        const unsigned dirty = bg ? word(memory.ewram + bg_dirty + 2 * bg) : 0;
        const unsigned layout = control | ((memory.io[0] & 7u) << 16) | (unsigned(battle(memory)) << 19);
        const auto hw = background(memory, bg);
        if (row.y == height || row.map != id || row.address != address || row.graphics != graphics ||
            row.control != layout || row.origin != origin || row.fine != fine || row.flags != flags || row.dirty != dirty || row.epoch != room_epoch ||
            (!row.definitions && y == 80)) {
            validated_fields &= ~(1u << bg);
            row = field_row(memory, bg, y, &row);
            row.map = id;
            row.address = address;
            row.graphics = graphics;
            row.control = layout;
            row.origin = origin;
            row.fine = fine;
            row.flags = flags;
            row.dirty = dirty;
            row.epoch = room_epoch;
        }
        row.hardware = hw;
        row.seen_y = y;
    }
    const auto& hw = row.hardware;
    const bool bpp8 = control & 128;
    const unsigned mosaic = (control & 64) ? memory.io[38] & 255 : 0;
    const int mw = 256 << ((control >> 14) & 1), mh = 256 << ((control >> 15) & 1);
    const unsigned vertical = 1 + (mosaic >> 4);
    const int horizontal = 1 + int(mosaic & 15);
    const bool field = row.definitions && !mixed_room_frame && !bpp8 && !mosaic;
    // A field's live ring only covers the native screen. When its map cannot
    // be established, leave the strip transparent instead of wrapping that ring.
    const bool field_signature = bg > 0 && field_tilemaps(memory);
    // SELECT's party cards are BG0, not OBJ. Their 256-wide map at 06006000
    // wraps the cards back into our side strips. The UI flag can clear
    // before the closing frame's VRAM/OAM DMA, so also recognize its live
    // tilemap's D2C0 blank. The HUD loader uses palette 13 and
    // characters 2C0..37F (0600D800..0600EFFF). Clip only those UI tiles.
    const bool party_hud = gpsp_wide_profile && bg == 0 &&
        (start + int(count) <= 0 || start >= int(native_width)) &&
        memory.ewram[engine_mode] >= 2 && memory.ewram[engine_mode] <= 7 &&
        ((memory.ewram[0x195e2] & 2) || word(memory.vram+0x6000)==0xd2c0) && !(memory.io[0] & 7) &&
        (control & 0xff8c) == 0x0c08;
    // Project signed live scroll changes from the verified world origin.
    const auto delta = [](int live, int anchor) { return int(unsigned(live - anchor + 256) & 511) - 256; };
    const int left = field ? row.layer.world_x + delta(hw.hofs, row.layer.hofs) : hw.hofs;
    const int ty = field ? int(y) + row.layer.world_y + delta(hw.vofs, row.layer.vofs)
                         : ((int(mosaic ? y - y % vertical : y) + hw.vofs) & (mh - 1));
    for (unsigned i = 0; i < count;) {
        int x = start + int(i);
        if (mosaic) x -= wrap(x, horizontal);
        const int tx = field ? x + left : ((x + left) & (mw - 1));
        const unsigned span = mosaic ? 1 : std::min(count - i, 8u - (unsigned(tx) & 7));
        int entry;
        // Off-screen slots in the GBA ring have no world-coordinate tag.
        // A shared tile can use the live entry only inside the verified
        // streamed footprint and when its screen phase matches the map.
        const int within_tile = unsigned(x + hw.hofs) & 7;
        const int tile_left = x - within_tile;
        const bool shared_tile = tile_left < int(native_width) && tile_left + 8 > 0;
        const bool streamed = field && tx >= row.stream_left && tx < row.stream_left + 256 &&
                              ty >= row.stream_top && ty < row.stream_top + 176 &&
                              tx - row.stream_left == ((x + hw.hofs) & 255) &&
                              ty - row.stream_top == ((int(y) + hw.vofs) & 255);
        if (field) entry = text_entry(row.layer, row.definitions, tx, ty);
        else entry = -1;
        if (field ? entry >= 0 && shared_tile && streamed : !field_signature) {
            const unsigned vx = (x + hw.hofs) & (mw - 1);
            const unsigned vy = (int(mosaic ? y - y % vertical : y) + hw.vofs) & (mh - 1);
            const unsigned screen = ((vx >> 8) + (vy >> 8) * (mw >> 8)) * 2048u;
            const unsigned tile = 32 * ((vy >> 3) & 31) + ((vx >> 3) & 31);
            entry = word(memory.vram + ((hw.screen + screen + 2 * tile) & 0xffff));
        }
        if (entry < 0 || (party_hud && (entry & 0xf000) == 0xd000 &&
                         (entry & 1023) >= 0x2c0 && (entry & 1023) < 0x380)) {
            if (field) warnings |= clipped_map;
            std::fill_n(output + i, span, std::uint8_t{0});
            i += span;
            continue;
        }
        const unsigned col = tx & 7, flip = entry & 0x400 ? 7u : 0u;
        const unsigned line = (ty & 7) ^ ((entry & 0x800) ? 7 : 0);
        const unsigned palette = (entry >> 12) * 16;
        const unsigned base = (hw.characters + ((entry & 1023) * 8 + line) * (bpp8 ? 8 : 4)) & 0xffff;
        const auto* texels = memory.vram + base;
        for (unsigned k = 0; k < span; ++k) {
            const unsigned pixel = (col + k) ^ flip;
            if (bpp8) output[i + k] = texels[pixel];
            else {
                const unsigned color = (texels[pixel / 2] >> (4 * (pixel & 1))) & 15;
                output[i + k] = color ? palette + color : 0;
            }
        }
        i += span;
    }
}

extern "C" void gpsp_wide_actor(unsigned pc) {
    if(!gpsp_wide_profile)return;
    if (pc == 0x080106cc) { ++room_epoch; return; }
    if (has_pc(pc, {0x0801de30, 0x0801df88, 0x0801e2ac, 0x0801e8fc, 0x08020790})) {
        if (ewram[game_mode] == 1) {
            scripted_cue = true;
            if (pc == 0x08020790) camera_snap = true;
            if (pc == 0x0801de30 || pc == 0x0801df88) {
                const auto* duration = actor_address(reg[0], 4);
                camera_snap |= duration && pointer(duration) == 0;
            }
        }
        return;
    }
    if (pc == 0x08035600) {
        // Four draw_sprites paths reach this shared helper. The call from
        // 0x0802d754 is script logic and never authorizes a widened result.
        sprite_scope_stack = has_pc(reg[14], {0x080308e5, 0x080309c5, 0x08030abd, 0x08030b0f}) ? reg[13] : 0;
        return;
    }
    if (pc == 0x080357cc) { sprite_scope_stack = 0; return; }
    if (pc == pending.returned && reg[13] == pending.stack) {
        if (gpsp_wide_enabled && gpsp_wide_allow_actors && pending.visible && reg[0] == 0) {
            reg[0] = 1;
            ++actors.admitted;
        }
        pending = {};
        return;
    }
    if (pc != 0x080357d0 && pc != 0x08035820) return;
    const bool looping = pc == 0x08035820;
    ++(looping ? actors.looping : actors.plain);
    if (!gpsp_wide_enabled || !gpsp_wide_allow_actors) return;
    const auto link = reg[14];
    const bool scenery = link == (looping ? 0x08030bd7u : 0x08030be9u);
    const bool scoped = sprite_scope_stack && sprite_scope_stack >= reg[13] && sprite_scope_stack - reg[13] < 64 &&
        (looping ? link == 0x080357c3 : has_pc(link, {0x080356a7, 0x080356cf, 0x080356eb, 0x08035731,
                                                     0x08035757, 0x0803577d, 0x080357ad}));
    if (!scenery && !scoped) { ++actors.rejected; return; }
    const auto admits = [&] {
        const auto* rectangle = actor_address(reg[0], 8);
        const auto* position = actor_address(reg[1], 4);
        const auto* size = actor_address(reg[2], 4);
        if (!rectangle || !position || !size || word(rectangle + 4) != native_width ||
            word(rectangle + 6) != height || (scenery && (word(size) != 32 || word(size + 2) != 32)) ||
            word(size) > 256 || word(size + 2) > 256 ||
            !ram(live_memory(), pointer(ewram + graphics_pointer), 8)) return false;
        const int x = static_cast<std::int16_t>(word(rectangle));
        const int y = static_cast<std::int16_t>(word(rectangle + 2));
        const int px = static_cast<std::int16_t>(word(position)), py = static_cast<std::int16_t>(word(position + 2));
        // Both sprite callers can supply a layer-relative view. Keep the
        // original vertical test, including its special case for looped maps.
        unsigned actor_layer = ewram[0x5c0e] >> 6;
        if (looping) {
            if (const auto* actor = actor_address(reg[3], 0xcc); actor && (actor[0xcb] & 128))
                actor_layer = (actor[0xbd] >> 5) & 3;
        }
        const unsigned layer_size = actor_layer < 3 ? ewram[layer_info + 4 * actor_layer] : 0;
        if (py < y) {
            if (!looping || !(ewram[0x5c11] & 16) || actor_layer >= 3) return false;
            const int map_height = 256 * (1 + ((layer_size >> 3) & 7));
            if (py < int(std::uint16_t(y + int(height) - map_height))) return false;
        }
        if (py - int(word(size + 2)) > y + int(height)) return false;
        const int half = word(size) / 2;
        const auto overlaps = [&](int point) {
            return point + half >= x - int(margin) && point - half <= x + int(native_width + margin);
        };
        if (overlaps(px)) return true;
        if (looping && (ewram[0x5c11] & 32) && actor_layer < 3) {
            const int width = 256 * (1 + (layer_size & 7));
            return overlaps(px - width) || overlaps(px + width);
        }
        return false;
    };
    const bool visible = admits();
    if (visible) pending = {link & ~1u, reg[13], true};
    else ++actors.rejected;
}

void log_actors(diagnostic::Buffer* output) {
    output->print( "actor_jit_sites=%u actor_plain=%u actor_loop=%u actor_rejected=%u actor_admitted=%u\n",
                 gpsp_wide_jit_sites, actors.plain, actors.looping, actors.rejected, actors.admitted);
    actors = {};
}

void log_actors(std::FILE* output) {
    char text[1024]; diagnostic::Buffer buffer(text,sizeof text);
    log_actors(&buffer); buffer.finish(); std::fputs(text,output);
}

const char* status_name(Status status) {
    constexpr const char* names[]{"off", "display_mode", "overlay", "invalid_memory", "map_bounds",
                                  "tilemap_mismatch", "map_edge", "clipped_object", "seam_mismatch", "matched"};
    return names[static_cast<unsigned>(status)];
}

const char* mode_name(Mode mode) {
    constexpr const char* names[]{"normal", "enhanced"};
    return names[static_cast<unsigned>(mode)];
}

void select_profile(unsigned profile){gpsp_wide_profile=profile==1;reset_after_state();}

void reset_after_state() {
    set_sky_reveal(0);
    pending={};
    sprite_scope_stack=0;
    scripted_cue=camera_snap=false;
    ++room_epoch;
    gpsp_wide_scanlines=0;
    gpsp_wide_begin();
}

CinematicSignal cinematic_signal(bool rendered) {
    const auto memory = live_memory();
    const unsigned mode = ewram[game_mode];
    const bool field = field_tilemaps(memory);
    const bool room_current = !mixed_room_frame && frame_epoch == room_epoch &&
                              frame_room == word(ewram + map_number);
    const unsigned engine = ewram[engine_mode];
    const bool in_battle = battle_engine(memory);
    const bool overworld = engine >= 2 && engine <= 7;
    // START opens MODE_DROPDOWN. Entering Goods/Equip/Status takes the
    // route-0 pause menu through dispatcher state 9 with exit reason 2.
    const bool pause = (overworld && mode == 14) ||
        ((engine == 9 || (overworld && mode == 10)) &&
         ewram[menu_route] == 0 && ewram[overworld_exit] == 2);
    const bool startup = !in_battle && !overworld && !pause;
    const bool native_scene = !in_battle && !pause &&
        (mode == 4 || mode == 7 || mode == 10 || mode == 11 ||
         mode == 12 || mode == 13 || dedicated_ui(memory));
    const bool captured = gpsp_wide_scanlines == height;
    const unsigned required_fields = (memory.io[0] >> 8) & 14;
    const bool field_ready = field && room_current && required_fields &&
                             (validated_fields & required_fields) == required_fields;
    const bool ready = captured && (in_battle ||
        (!(memory.io[0] & 128) && (field_ready || (!field && !pause && !native_scene))));
    const bool scripted = !in_battle && !pause && mode == 1;
    // Keep a transition seen anywhere in this rendered frame, even if the
    // guest enters battle or changes registers before the video callback.
    // Never retain observations across an unrendered/disabled-margin frame.
    const bool encounter = encounter_entry(memory) || (captured && encounter_scanout.entry);
    const bool encounter_flash = (captured && encounter_scanout.affected) ||
        (encounter_entry(memory) && (memory.io[0] & 0x100));
    const CinematicSignal result{scripted, !in_battle && !pause &&
        (scripted_cue || (scripted && (ewram[game_mode + 1] & 16))),
        !in_battle && (native_scene || (!pause && camera_snap)),
        overworld && mode == 0, ready, startup,
        (overworld && field && (mode == 0 || mode == 1)) ||
            (in_battle && battle(memory) && !(memory.io[0] & 128)), pause, in_battle,
        field && (!room_current || (rendered && !field_ready)), encounter, encounter_flash,
        in_battle && battle(memory) && !(memory.io[0] & 128) &&
            captured && encounter_scanout.battle_rows == height,
        captured ? encounter_scanout.first : height, captured ? encounter_scanout.battle_rows : 0};
    signal_camera_snap = camera_snap;
    scripted_cue = camera_snap = false;
    return result;
}

void CinematicBorders::update(CinematicSignal signal, std::uint64_t now, bool enhanced, bool animate, bool rendered, unsigned guest_speed) {
    if (signal.startup || signal.immediate || signal.render_gap) can_reveal_=false;
    else if (rendered) can_reveal_=signal.ready;
    if (!rendered) signal.ready=can_reveal_;
    const unsigned elapsed = !animate && enhanced && !signal.pause && (signal.cue || latched_) ? duration : last_ ? std::min<std::uint64_t>(now - last_, duration) : 0;
    last_ = now;
    if (signal.startup) {
        reason_ = "startup";
        position_ = duration;
        closing_ = true;
        started_ = paused_ = latched_ = encounter_pending_ = false;
        exploration_frames_ = 0;
        return;
    }
    started_ |= signal.playable;
    if (enhanced && signal.encounter) {
        reason_ = "encounter-entry";
        encounter_pending_ = closing_ = true;
        // Close in 60 ms at 1x, inside the verified five-frame warning.
        // Scale only this closing animation for fast-forward; opening and
        // every other cinematic/menu transition retain their normal 350 ms.
        const unsigned close_us = 60000 / std::clamp(guest_speed, 1u, 5u);
        const unsigned step = std::min<std::uint64_t>(duration, std::uint64_t(elapsed) * duration / close_us);
        // Restoring into an effect / a late trigger has no animation budget.
        position_ = (!animate || signal.encounter_flash) ? duration : std::min(duration, position_ + step);
        return;
    }
    if (signal.battle) {
        if (enhanced && encounter_pending_ && !(rendered && signal.ready && signal.battle_background)) {
            reason_ = "encounter-battle-prepare";
            position_ = duration;
            closing_ = false; // Keep preparing new margins, never reuse the flash.
            return;
        }
        encounter_pending_ = false;
        reason_ = enhanced ? "battle" : "manual-normal";
        latched_ = paused_ = false;
        closing_ = !enhanced;
        exploration_frames_ = 0;
        if (closing_) position_ = std::min(duration, position_ + elapsed);
        else if (started_ && signal.ready) position_ -= std::min(position_, elapsed);
        return;
    }
    encounter_pending_ = false;
    if (signal.cue) latched_ = true;
    if (signal.cue || signal.scripted || signal.immediate || !signal.exploration) exploration_frames_ = 0;
    else if (latched_ && ++exploration_frames_ >= 6) latched_ = false;

    if (signal.pause) {
        reason_ = "pause-menu";
        paused_ = closing_ = true;
        if (started_) position_ = std::min(duration, position_ + elapsed);
        return;
    }
    if (paused_ && !signal.playable && !signal.immediate) {
        reason_ = "menu-exit-prepare";
        closing_ = false;
        return;
    }
    paused_ = false;
    closing_ = !enhanced || latched_ || signal.immediate;
    reason_ = !enhanced ? "manual-normal" : signal.immediate ? "native-policy" :
        latched_ ? "cinematic-cue" : signal.exploration ? "exploration" : "dialogue-or-gameplay";
    if (!started_) {
        position_ = duration;
        closing_ = !enhanced || signal.immediate;
        return;
    }
    if (signal.immediate) position_ = duration;
    else if (closing_) position_ = std::min(duration, position_ + elapsed);
    else if (signal.ready) position_ -= std::min(position_, elapsed);
    // Readiness gates revealing new scenery; it never requests a new aspect
    // ratio. Keep the current position and keep preparing current-frame data.
    // Startup, native scenes, menus and verified cinematic cues still close.
    else reason_ = position_ ? "awaiting-margins" : "render-gap-hold";
}

float CinematicBorders::width() const {
    const float t = static_cast<float>(position_) / duration;
    return margin * t * t * (3.f - 2.f * t);
}

RenderDebug render_debug() {
    const auto memory = live_memory();
    const bool current = !mixed_room_frame && frame_epoch == room_epoch && frame_room == word(ewram + map_number);
    const unsigned required = (io_registers[0] >> 8) & 14;
    const bool valid = gpsp_wide_scanlines == height && current &&
        (!field_tilemaps(memory) || (validated_fields & required) == required);
    const char* kind = gpsp_wide_scanlines != height ? "transition" : centered_ui ? "centered-ui" :
        uses_field ? "field" : battle(memory) ? "battle" : memory.io[0] & 0xe000 ? "windowed-ppu" :
        memory.io[0] & 7 ? "affine-bitmap" : "ppu-tiled";
    return {word(ewram + map_number), ewram[game_mode], ewram[engine_mode], gpsp_wide_scanlines == height ? validated_fields : 0,
            warnings, kind, bool(gpsp_wide_enabled), valid,
            sky_reveal && gpsp_wide_enabled && sunflower_sky_layout(),
            uses_field, mixed_room_frame, signal_camera_snap, current,
            room_epoch, frame_epoch, empty_pending_fields};
}

void log_forced(diagnostic::Buffer* output, unsigned long long frames, unsigned long long scanline_us, unsigned long long frontend_us) {
    output->print( "wide scene=%s map=%04x frames=%llu ppu_frames=%u ppu_measured_us=%llu compositor_us=%llu",
                 scene, map_id, frames, ppu_frames, scanline_us, frontend_us);
    if (interval_warnings & bad_layout) output->append(" invalid_map_layout");
    if (interval_warnings & unsure_map) output->append(" unconfirmed_live_map");
    if (interval_warnings & mismatch) output->append(" partial_tilemap_mismatch");
    if (interval_warnings & clipped_map) output->append(" outside_map_bounds");
    if (interval_warnings & incomplete) output->append(" incomplete_scanline_capture");
    output->append("\n");
    interval_warnings = ppu_frames = 0;
}

void log_forced(std::FILE* output, unsigned long long frames, unsigned long long scanline_us, unsigned long long frontend_us) {
    char text[1024]; diagnostic::Buffer buffer(text,sizeof text);
    log_forced(&buffer, frames, scanline_us, frontend_us); buffer.finish(); std::fputs(text,output);
}

Frame Presentation::forced(const void* pixels, std::size_t pitch, Memory memory) {
    forced_into(canvas_.data(), wide_width, pixels, pitch, memory);
    return {canvas_.data(), wide_width, 2 * wide_width};
}

void Presentation::forced_into(std::uint16_t* dest, std::size_t stride, const void* pixels,
                               std::size_t pitch, Memory memory, bool preserve_margins) {
    const bool complete = gpsp_wide_scanlines == height;
    if (complete) ++ppu_frames;
    else if (gpsp_wide_enabled) warnings |= incomplete;
    const auto* native = static_cast<const std::uint8_t*>(pixels);
    const auto backdrop = memory.io[0] & 128 ? std::uint16_t{0xffff} : memory.palette565[0];
    for (unsigned y = 0; y < height; ++y) {
        auto* out = dest + y * stride;
        const auto* strip = gpsp_wide_pixels + y * 2 * margin;
        if (!preserve_margins) {
            if (complete) {
                std::memcpy(out, strip, 2 * margin);
                std::memcpy(out + margin + native_width, strip + margin, 2 * margin);
            } else {
                std::fill_n(out, margin, backdrop);
                std::fill_n(out + margin + native_width, margin, backdrop);
            }
        }
        std::memcpy(out + margin, native + y * pitch, 2 * native_width);
    }
    scene = !complete ? "transition" : memory.io[0] & 128 ? "forced-blank" : centered_ui ? "centered-ui" : uses_field ? "field" : battle(memory) ? "battle" :
            memory.io[0] & 0xe000 ? "windowed-ppu" : memory.io[0] & 7 ? "affine-bitmap" : "tiled-ppu";
    map_id = word(memory.ewram + map_number);
    interval_warnings |= warnings;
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
        layer.loop_x = (memory.ewram[map_scroll_flags] & 32) || (info[0] >> 6) == 3 || (scroll[0x35] & 16);
        layer.loop_y = (memory.ewram[map_scroll_flags] & 16) || (info[1] & 3) == 3 || (scroll[0x35] & 16);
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
