#include "gpu_ppu.h"

#include "gba_color.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <utility>
#include <vector>

#include <psp2/io/stat.h>
#include <vita2d.h>

namespace vita::gpu_ppu {
namespace {

constexpr int kWidth = 240;
constexpr int kHeight = 160;
constexpr int kAtlas = 512;
constexpr unsigned kSlots = (kAtlas / 8) * (kAtlas / 8);
constexpr unsigned kMaxQuads = 11000;
constexpr std::uint32_t kSolid = 1u << 31;
constexpr std::uint32_t kColor256 = 1u << 22;
constexpr unsigned kVramBytes = 96 * 1024;
constexpr unsigned kOffsetMask = 0x1ffff;
constexpr unsigned kEffectShift = 23;
constexpr int kSpriteSize[3][4][2] = {
    {{8, 8}, {16, 16}, {32, 32}, {64, 64}},
    {{16, 8}, {32, 8}, {32, 16}, {64, 32}},
    {{8, 16}, {8, 32}, {16, 32}, {32, 64}}
};
static_assert(kMaxQuads * 6 * sizeof(vita2d_texture_vertex) + 4096 <= kVertexPoolBytes);

using Registers = std::array<std::uint8_t, 0x60>;
enum class Fallback : unsigned {
    none, unavailable, gaps, video_write, obj_window, alpha, display_mode,
    bg_mosaic, obj_affine, obj_alpha, obj_mosaic, capacity, count
};
constexpr const char* kReasons[]{"none", "unavailable", "gaps", "video_write",
    "obj_window", "alpha", "display_mode", "bg_mosaic", "obj_affine",
    "obj_alpha", "obj_mosaic", "capacity"};
std::array<unsigned, unsigned(Fallback::count)> fallback{};
unsigned gpu_frames = 0, replay_rows = 0;
unsigned last_display = 0, last_blend = 0;
std::array<unsigned, 3> changed_video{};

unsigned half(const std::uint8_t* p) {
    return p[0] | (unsigned(p[1]) << 8);
}

unsigned half(const Registers& r, unsigned offset) {
    return half(r.data() + offset);
}

std::uint32_t rgba(unsigned color) {
    std::uint8_t rgb[3];
    gba::color::to_rgb888(static_cast<std::uint16_t>(color), rgb);
    return RGBA8(rgb[0], rgb[1], rgb[2], 255);
}

unsigned adjust(unsigned color, unsigned effect) {
    if (!effect) return color;
    return effect <= 16 ? gba::color::brighten_gba555(color, effect)
                        : gba::color::darken_gba555(color, effect - 16);
}

struct Quad {
    std::uint16_t slot;
    std::int16_t x0, y0, x1, y1;
    std::uint8_t u0, v0, u1, v1;
};

struct Clip {
    int left, top, right, bottom;
    unsigned layers;
};

struct Frame {
    std::array<std::uint8_t, kVramBytes> vram{};
    std::array<std::uint8_t, 1024> oam{}, palette{};
    std::array<Registers, kHeight> rows{};
    std::vector<std::uint32_t> keys;
    std::vector<Quad> quads;
};

struct Backend {
    vita2d_texture* atlas = nullptr;
    Frame first, second;
    Frame* work = &first;
    Frame* output = &second;
    std::array<std::uint8_t, kVramBytes> last_vram{};
    std::array<std::uint8_t, 1024> last_palette{};
    std::array<std::uint32_t, kSlots> last_keys{};
    std::array<std::uint16_t, kSlots * 2> key_lookup{};
    std::array<std::uint8_t, kHeight> unsupported_obj{};
    unsigned lines = 0;
    std::uint32_t epoch = 0;
    bool eligible = false, output_valid = false;
    bool too_complex = false;
    Fallback reason = Fallback::unavailable;

    ~Backend() { if (atlas) vita2d_free_texture(atlas); }

    void quad(std::uint32_t key, int x, int y, const Clip& clip,
              bool flip_x = false, bool flip_y = false, bool solid = false) {
        const int x0 = std::max(clip.left, x), x1 = solid ? clip.right : std::min(clip.right, x + 8);
        const int y0 = std::max(clip.top, y), y1 = solid ? clip.bottom : std::min(clip.bottom, y + 8);
        if (x0 >= x1 || y0 >= y1 || too_complex) return;
        unsigned hash = (key * 2654435761u) >> 19;
        while (key_lookup[hash] && work->keys[key_lookup[hash] - 1] != key)
            hash = (hash + 1) & (key_lookup.size() - 1);
        if (work->quads.size() == kMaxQuads ||
            (!key_lookup[hash] && work->keys.size() == kSlots)) {
            too_complex = true;
            return;
        }
        if (!key_lookup[hash]) {
            work->keys.push_back(key);
            key_lookup[hash] = work->keys.size();
        }
        int u0 = x0 - x, u1 = x1 - x, v0 = y0 - y, v1 = y1 - y;
        if (flip_x) { u0 = 8 - u0; u1 = 8 - u1; }
        if (flip_y) { v0 = 8 - v0; v1 = 8 - v1; }
        if (solid) { u0 = v0 = 1; u1 = v1 = 7; }
        work->quads.push_back({static_cast<std::uint16_t>(key_lookup[hash] - 1),
            static_cast<std::int16_t>(x0), static_cast<std::int16_t>(y0),
            static_cast<std::int16_t>(x1), static_cast<std::int16_t>(y1),
            static_cast<std::uint8_t>(u0), static_cast<std::uint8_t>(v0),
            static_cast<std::uint8_t>(u1), static_cast<std::uint8_t>(v1)});
    }
};

std::unique_ptr<Backend> gpu;

int window_end(unsigned bounds, int limit) {
    const int start = bounds >> 8, end = bounds & 255;
    return end > limit || start > end ? limit : end;
}

unsigned active_windows(const Registers& r, int y) {
    unsigned mask = 0;
    for (unsigned i = 0; i < 2; ++i) {
        const unsigned v = half(r, 0x44 + 2 * i);
        if ((half(r, 0) & (0x2000u << i)) && y >= int(v >> 8) && y < window_end(v, kHeight))
            mask |= 1u << i;
    }
    return mask;
}

bool same_band(const Registers& a, const Registers& b, int top, int y) {
    return half(a, 0) == half(b, 0) && std::memcmp(a.data() + 8, b.data() + 8, 24) == 0 &&
           std::memcmp(a.data() + 0x40, b.data() + 0x40, 12) == 0 &&
           std::memcmp(a.data() + 0x50, b.data() + 0x50, 6) == 0 &&
           active_windows(a, top) == active_windows(b, y);
}

unsigned layer_effect(const Registers& r, unsigned layer) {
    const unsigned blend = half(r, 0x50);
    const unsigned mode = (blend >> 6) & 3;
    const unsigned strength = std::min(16u, half(r, 0x54) & 31u);
    if (mode < 2 || !(blend & (1u << layer)) || !strength) return 0;
    return mode == 2 ? strength : 16 + strength;
}

std::uint32_t tile_key(unsigned address, bool color256, unsigned palette, unsigned effect) {
    return address | (palette << 17) | (color256 ? kColor256 : 0) | (effect << kEffectShift);
}

void background(Backend& state, const Registers& r, unsigned layer, const Clip& clip) {
    const unsigned cnt = half(r, 8 + layer * 2);
    const unsigned chars = ((cnt >> 2) & 3) * 0x4000;
    const unsigned map = ((cnt >> 8) & 31) * 0x800;
    const unsigned hofs = half(r, 0x10 + 4 * layer) & 511;
    const unsigned vofs = half(r, 0x12 + 4 * layer) & 511;
    const unsigned width = cnt & 0x4000 ? 64 : 32;
    const unsigned height = cnt & 0x8000 ? 64 : 32;
    const bool color256 = cnt & 0x80;
    const unsigned effect = clip.layers & 32u ? layer_effect(r, layer) : 0;
    for (int y = clip.top - int((clip.top + vofs) & 7); y < clip.bottom; y += 8) {
        const unsigned ty = ((unsigned(y) + vofs) >> 3) & (height - 1);
        for (int x = clip.left - int((clip.left + hofs) & 7); x < clip.right; x += 8) {
            const unsigned tx = ((unsigned(x) + hofs) >> 3) & (width - 1);
            const unsigned block = (tx >> 5) + (ty >> 5) * (width >> 5);
            const unsigned off = map + block * 0x800 + ((ty & 31) * 32 + (tx & 31)) * 2;
            if (off + 2 > kVramBytes) continue;
            const unsigned entry = half(state.work->vram.data() + off);
            const unsigned address = chars + (entry & 1023) * (color256 ? 64 : 32);
            if (address >= kVramBytes) continue;
            state.quad(tile_key(address, color256, color256 ? 0 : entry >> 12, effect),
                       x, y, clip, entry & 0x400, entry & 0x800);
        }
    }
}

bool alpha_is_identity(unsigned alpha) {
    return (alpha & 31) >= 16 && !(alpha & 0x1f00);
}

bool obj_alpha_requires_software(unsigned blend, unsigned alpha) {
    return ((blend >> 6) & 3u) >= 2u || ((blend & 0x3f00u) && !alpha_is_identity(alpha));
}

void index_unsupported_objects(Backend& state) {
    state.unsupported_obj.fill(0);
    for (unsigned index = 0; index < 128; ++index) {
        const auto* obj = state.work->oam.data() + index * 8;
        const auto a0 = half(obj), a1 = half(obj + 2);
        const auto shape = a0 >> 14, size = a1 >> 14, mode = (a0 >> 10) & 3;
        const bool affine = a0 & 0x100, doubled = a0 & 0x200;
        if ((!affine && doubled) || shape == 3 || mode >= 2) continue;
        const unsigned flags = (affine ? 1u : 0u) | ((a0 & 0x1000) ? 2u : 0u) |
                               (mode == 1 ? 4u : 0u);
        if (!flags) continue;
        const int scale = affine && doubled ? 2 : 1;
        const int x = int(a1 & 511) - ((a1 & 256) ? 512 : 0);
        int y = a0 & 255;
        if (y >= kHeight) y -= 256;
        if (x >= kWidth || x + kSpriteSize[shape][size][0] * scale <= 0) continue;
        const int bottom = std::min(kHeight, y + kSpriteSize[shape][size][1] * scale);
        for (int row = std::max(0, y); row < bottom; ++row)
            state.unsupported_obj[row] |= flags;
    }
}

bool sprites(Backend& state, const Registers& r, unsigned display, int priority, const Clip& clip) {
    for (int index = 127; index >= 0; --index) {
        const auto* obj = state.work->oam.data() + 8 * index;
        const unsigned a0 = half(obj), a1 = half(obj + 2), a2 = half(obj + 4);
        const unsigned shape = a0 >> 14, size = a1 >> 14, mode = (a0 >> 10) & 3;
        const bool affine = a0 & 0x100, doubled = a0 & 0x200;
        if ((!affine && doubled) || shape == 3 || mode >= 2 || int((a2 >> 10) & 3) != priority)
            continue;
        const int width = kSpriteSize[shape][size][0], height = kSpriteSize[shape][size][1];
        const int x = int(a1 & 511) - ((a1 & 256) ? 512 : 0);
        int y = a0 & 255;
        if (y >= kHeight) y -= 256;
        const int extent = affine && doubled ? 2 : 1;
        if (x >= clip.right || x + width * extent <= clip.left ||
            y >= clip.bottom || y + height * extent <= clip.top)
            continue;
        // Keep the reference compositor for effects that need its exact
        // affine sampling or 5-bit second-layer color arithmetic.
        const bool semitransparent = mode == 1 &&
            obj_alpha_requires_software(half(r, 0x50), half(r, 0x52));
        if (affine || semitransparent || (a0 & 0x1000)) {
            state.reason = affine ? Fallback::obj_affine :
                semitransparent ? Fallback::obj_alpha : Fallback::obj_mosaic;
            return false;
        }
        const bool color256 = a0 & 0x2000, fx = a1 & 0x1000, fy = a1 & 0x2000;
        const unsigned palette = color256 ? 16 : 16 + (a2 >> 12);
        for (int ty = 0; ty < height / 8; ++ty) {
            const int cy = fy ? height / 8 - 1 - ty : ty;
            for (int tx = 0; tx < width / 8; ++tx) {
                const int cx = fx ? width / 8 - 1 - tx : tx;
                const unsigned step = color256 ? 2 : 1;
                const unsigned offset = display & 64 ? (cy * (width / 8) + cx) * step
                                                     : cy * 32 + cx * step;
                const unsigned address = 0x10000 + ((a2 & 1023) + offset) * 32;
                if (address < kVramBytes)
                    state.quad(tile_key(address, color256, palette, 0), x + 8 * tx, y + 8 * ty,
                               clip, fx, fy);
            }
        }
    }
    return true;
}

bool band(Backend& state, const Registers& r, const Clip& clip) {
    const unsigned display = half(r, 0);
    const bool blank = display & 0x80;
    const unsigned effect = clip.layers & 32u ? layer_effect(r, 5) : 0;
    const unsigned backdrop = blank ? 0x7fff : adjust(half(state.work->palette.data()), effect) & 0x7fff;
    state.quad(kSolid | backdrop, clip.left, clip.top, clip, false, false, true);
    if (blank) return true;
    for (int priority = 3; priority >= 0; --priority) {
        for (int layer = 3; layer >= 0; --layer) {
            if ((clip.layers & (1u << layer)) && (display & (0x100u << layer)) &&
                int(half(r, 8 + 2 * layer) & 3) == priority)
                background(state, r, layer, clip);
        }
        if ((clip.layers & 16u) && (display & 0x1000u) && !sprites(state, r, display, priority, clip))
            return false;
    }
    return !state.too_complex;
}

bool build(Backend& state) {
    state.key_lookup.fill(0);
    state.work->keys.clear();
    state.work->quads.clear();
    state.too_complex = false;
    for (int top = 0; top < kHeight;) {
        const auto& r = state.work->rows[top];
        const unsigned display = half(r, 0);
        int bottom = top + 1;
        while (bottom < kHeight && same_band(r, state.work->rows[bottom], top, bottom)) ++bottom;
        if (!(display & 0x6000u) || (display & 0x80u)) {
            if (!band(state, r, {0, top, kWidth, bottom, 63})) return false;
        } else {
            const unsigned active = active_windows(r, top);
            const unsigned h[2]{half(r, 0x40), half(r, 0x42)};
            std::array<int, 6> edges{0, kWidth, kWidth, kWidth, kWidth, kWidth};
            for (unsigned i = 0; i < 2; ++i) {
                if (!(active & (1u << i))) continue;
                edges[2 + i * 2] = std::min(kWidth, int(h[i] >> 8));
                edges[3 + i * 2] = window_end(h[i], kWidth);
            }
            std::sort(edges.begin(), edges.end());
            for (unsigned i = 1; i < edges.size(); ++i) {
                const int left = edges[i - 1];
                if (left == edges[i]) continue;
                unsigned mask = half(r, 0x4a) & 63;
                for (int win = 1; win >= 0; --win) {
                    if ((active & (1u << win)) && left >= int(h[win] >> 8) &&
                        left < window_end(h[win], kWidth))
                        mask = (half(r, 0x48) >> (8 * win)) & 63;
                }
                if (!band(state, r, {left, top, edges[i], bottom, mask})) return false;
            }
        }
        if (state.too_complex) return false;
        top = bottom;
    }
    return true;
}

Fallback supported(unsigned display, const std::uint8_t* io) {
    if (display & 0x80u) return Fallback::none;
    if (display & 0x8000u) return Fallback::obj_window;
    const unsigned blend = half(io + 0x50), alpha = half(io + 0x52);
    if (((blend >> 6) & 3u) == 1u && (blend & 0x3f) && (blend & 0x3f00) &&
        !((alpha & 31) >= 16 && !(alpha & 0x1f00))) return Fallback::alpha;
    const unsigned mode = display & 7u;
    if (mode != 0 && !(mode == 1 && !(display & 0xc00u))) return Fallback::display_mode;
    for (unsigned layer = 0; layer < 4; ++layer)
        if ((display & (0x100u << layer)) && (half(io + 8 + layer * 2) & 0x40u))
            return Fallback::bg_mosaic;
    return Fallback::none;
}

} // namespace

bool open() {
    SceIoStat stat{};
    if (sceIoGetstat("ux0:data/mother3/software-ppu", &stat) >= 0) return false;
    try {
        auto state = std::make_unique<Backend>();
        for (auto* f : {&state->first, &state->second}) {
            f->quads.reserve(kMaxQuads);
            f->keys.reserve(kSlots);
        }
        state->last_keys.fill(~0u);
        state->atlas = vita2d_create_empty_texture(kAtlas, kAtlas);
        if (!state->atlas) return false;
        vita2d_texture_set_filters(state->atlas, SCE_GXM_TEXTURE_FILTER_POINT,
                                   SCE_GXM_TEXTURE_FILTER_POINT);
        gpu = std::move(state);
        return true;
    } catch (const std::bad_alloc&) {
        return false;
    }
}

void close() { gpu.reset(); }

Line record(unsigned y, std::uint16_t display, const std::uint8_t* io, RasterMemory memory) {
    if (!gpu || y >= kHeight) return Line::software;
    auto& state = *gpu;
    if (y == 0) {
        state.lines = 0;
        video_write_kinds = 0;
        state.reason = supported(display, io);
        state.eligible = state.reason == Fallback::none;
        if (!state.eligible) {
            last_display = display;
            last_blend = half(io + 0x50);
        }
        state.epoch = video_write_epoch;
        if (state.eligible) {
            std::memcpy(state.work->vram.data(), memory.vram, kVramBytes);
            std::memcpy(state.work->oam.data(), memory.oam, 1024);
            std::memcpy(state.work->palette.data(), memory.palette, 1024);
            index_unsupported_objects(state);
        }
    }
    if (!state.eligible) return Line::software;
    state.reason = state.lines != y ? Fallback::gaps :
        state.epoch != video_write_epoch ? Fallback::video_write : supported(display, io);
    // Detect the same unwindowed sprite rejection on its first affected row
    // so the worker can begin immediately, instead of replaying at VBlank.
    if (state.reason == Fallback::none && (display & 0x7080u) == 0x1000u) {
        const auto flags = state.unsupported_obj[y];
        if (flags & 1u) state.reason = Fallback::obj_affine;
        else if (flags & 2u) state.reason = Fallback::obj_mosaic;
        else if ((flags & 4u) && obj_alpha_requires_software(half(io + 0x50), half(io + 0x52)))
            state.reason = Fallback::obj_alpha;
    }
    if (state.reason != Fallback::none) {
        last_display = display;
        last_blend = half(io + 0x50);
        state.eligible = false;
        replay_rows += state.lines;
        if (state.reason == Fallback::video_write)
            for (unsigned i = 0; i < changed_video.size(); ++i)
                if (video_write_kinds & (1u << i)) ++changed_video[i];
        return state.lines ? Line::replay : Line::software;
    }
    auto& row = state.work->rows[y];
    std::memcpy(row.data(), io, row.size());
    row[0] = display & 255;
    row[1] = display >> 8;
    ++state.lines;
    if (state.lines == kHeight && !build(state)) {
        if (state.reason == Fallback::none) state.reason = Fallback::capacity;
        state.eligible = false;
        replay_rows += state.lines;
        return Line::replay;
    }
    return Line::deferred;
}

unsigned replay_count() { return gpu->lines; }
const std::uint8_t* replay_io(unsigned y) { return gpu->work->rows[y].data(); }
RasterMemory replay_memory() {
    const auto& f = *gpu->work;
    return {f.vram.data(), f.oam.data(), f.palette.data()};
}

void latch() {
    if (!gpu) {
        ++fallback[unsigned(Fallback::unavailable)];
        return;
    }
    gpu->output_valid = gpu->eligible && gpu->lines == kHeight;
    if (gpu->output_valid) {
        ++gpu_frames;
        std::swap(gpu->work, gpu->output);
    } else {
        const auto reason = gpu->reason == Fallback::none ? Fallback::gaps : gpu->reason;
        ++fallback[unsigned(reason)];
    }
    gpu->eligible = false;
    gpu->reason = Fallback::unavailable;
}

void log_stats() {
    unsigned software = 0;
    for (auto count : fallback) software += count;
    std::fprintf(stderr, "[gpu-ppu] gpu=%u software=%u replay_rows=%u",
                 gpu_frames, software, replay_rows);
    for (unsigned i = 1; i < fallback.size(); ++i)
        if (fallback[i]) std::fprintf(stderr, " %s=%u", kReasons[i], fallback[i]);
    if (fallback[unsigned(Fallback::video_write)])
        std::fprintf(stderr, " vram=%u palette=%u oam=%u",
                     changed_video[0], changed_video[1], changed_video[2]);
    std::fprintf(stderr, " last_dispcnt=%04x last_bldcnt=%04x\n", last_display, last_blend);
    fallback.fill(0);
    changed_video.fill(0);
    gpu_frames = replay_rows = 0;
}

bool ready() { return gpu && gpu->output_valid; }

void upload() {
    auto& state = *gpu;
    const auto& f = *state.output;
    auto* pixels = static_cast<std::uint32_t*>(vita2d_texture_get_datap(state.atlas));
    const auto pitch = vita2d_texture_get_stride(state.atlas) / sizeof(*pixels);
    const bool same_palette = f.palette == state.last_palette;
    for (unsigned slot = 0; slot < f.keys.size(); ++slot) {
        const auto key = f.keys[slot];
        auto* start = pixels + (slot / (kAtlas / 8)) * 8 * pitch + (slot % (kAtlas / 8)) * 8;
        if (key & kSolid) {
            if (state.last_keys[slot] != key)
                for (unsigned y = 0; y < 8; ++y) std::fill_n(start + y * pitch, 8, rgba(key & 0x7fff));
        } else {
            const unsigned offset = key & kOffsetMask;
            const bool color256 = key & kColor256;
            const unsigned palette = (key >> 17) & 31;
            const unsigned effect = (key >> kEffectShift) & 63;
            const unsigned bytes = color256 ? 64 : 32;
            const unsigned span = std::min<unsigned>(bytes, kVramBytes - offset);
            if (state.last_keys[slot] == key && same_palette &&
                std::memcmp(f.vram.data() + offset, state.last_vram.data() + offset, span) == 0)
                continue;
            for (unsigned y = 0; y < 8; ++y) {
                for (unsigned x = 0; x < 8; ++x) {
                    const unsigned byte = color256 ? y * 8 + x : y * 4 + x / 2;
                    const unsigned packed = byte < span ? f.vram[offset + byte] : 0;
                    const unsigned index = color256 ? packed : (packed >> ((x & 1) * 4)) & 15;
                    start[y * pitch + x] = !index ? 0 :
                        rgba(adjust(half(f.palette.data() + (palette * 16 + index) * 2), effect));
                }
            }
        }
        state.last_keys[slot] = key;
    }
    // Slots outside this frame may reference an older snapshot.
    std::fill(state.last_keys.begin() + f.keys.size(), state.last_keys.end(), ~0u);
    state.last_vram = f.vram;
    state.last_palette = f.palette;
}

void draw() {
    auto& state = *gpu;
    const auto& quads = state.output->quads;
    // One atlas and one painter-ordered stream preserve the BG/OBJ tie rules.
    // Split only at the GXM index limit.
    constexpr unsigned kBatch = 65535 / 6;
    for (unsigned first = 0; first < quads.size(); first += kBatch) {
        const unsigned count = std::min<unsigned>(kBatch, quads.size() - first);
        auto* vertices = static_cast<vita2d_texture_vertex*>(
            vita2d_pool_memalign(count * 6 * sizeof(vita2d_texture_vertex), alignof(vita2d_texture_vertex)));
        if (!vertices) return;
        for (unsigned i = 0; i < count; ++i) {
            const auto& q = quads[first + i];
            const float u = (q.slot % (kAtlas / 8)) * 8, v = (q.slot / (kAtlas / 8)) * 8;
            const float x0 = 120 + 3 * q.x0, x1 = 120 + 3 * q.x1;
            const float y0 = 32 + 3 * q.y0, y1 = 32 + 3 * q.y1;
            const float u0 = (u + q.u0) / kAtlas, u1 = (u + q.u1) / kAtlas;
            const float v0 = (v + q.v0) / kAtlas, v1 = (v + q.v1) / kAtlas;
            auto* out = vertices + i * 6;
            out[0] = {x0, y0, 0.5f, u0, v0}; out[1] = {x1, y0, 0.5f, u1, v0};
            out[2] = {x0, y1, 0.5f, u0, v1}; out[3] = out[2];
            out[4] = out[1]; out[5] = {x1, y1, 0.5f, u1, v1};
        }
        vita2d_draw_array_textured(state.atlas, SCE_GXM_PRIMITIVE_TRIANGLES, vertices,
                                   count * 6, 0xffffffffu);
    }
}

} // namespace vita::gpu_ppu
