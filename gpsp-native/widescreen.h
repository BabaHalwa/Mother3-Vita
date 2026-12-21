// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "diagnostic_log.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>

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
enum class Mode { normal, enhanced };
const char* status_name(Status status);
const char* mode_name(Mode mode);
void log_forced(std::FILE* output, unsigned long long frames, unsigned long long scanline_us, unsigned long long frontend_us);
void log_forced(diagnostic::Buffer* output, unsigned long long frames, unsigned long long scanline_us, unsigned long long frontend_us);
void log_actors(std::FILE* output);
void log_actors(diagnostic::Buffer* output);

extern "C" int gpsp_wide_enabled;
extern "C" int gpsp_wide_allow_actors;
extern "C" int gpsp_wide_measure;
extern "C" unsigned gpsp_wide_scanlines, gpsp_wide_render_us;

struct CinematicSignal {
    bool scripted;
    bool cue;
    bool immediate;
    bool exploration;
    bool ready;
    bool startup = false;
    bool playable = false;
    bool pause = false;
    bool battle = false;
    bool render_gap = false;
    bool encounter = false;
    bool encounter_flash = false;
    bool battle_background = false;
    unsigned encounter_scanline = height;
    unsigned battle_scanlines = 0;
};

CinematicSignal cinematic_signal(bool rendered=true);
void reset_after_state();
void select_profile(unsigned profile);
extern "C" int gpsp_wide_profile;

// Visible fraction of the expanded margins; zero keeps native sampling.
void set_sky_reveal(float reveal);
extern "C" bool gpsp_wide_sky(unsigned bg);
extern "C" unsigned gpsp_wide_sky_x(int x);
extern "C" const std::uint8_t* gpsp_wide_sky_coordinates();
struct RenderDebug {
    unsigned map, mode, engine, layers, warnings;
    const char* scene;
    bool eligible, margins_valid, sunflower;
    bool uses_field, mixed_frame, camera_snap, room_current;
    unsigned room_epoch, frame_epoch, empty_pending;
};
RenderDebug render_debug();

class CinematicBorders {
public:
    void update(CinematicSignal signal, std::uint64_t now, bool enhanced = true, bool animate = true,
                bool rendered = true, unsigned guest_speed = 1);
    bool prepare_margins() const { return position_ < duration || !closing_; }
    float width() const;
    bool closing() const { return closing_; }
    const char* reason() const { return reason_; }

private:
    static constexpr unsigned duration = 350000;
    std::uint64_t last_ = 0;
    unsigned position_ = duration;
    unsigned exploration_frames_ = 0;
    bool latched_ = false;
    bool closing_ = true;
    bool started_ = false;
    bool paused_ = false;
    bool can_reveal_ = false;
    bool encounter_pending_ = false;
    const char* reason_ = "startup";
};

class Presentation {
public:
    Frame compose(bool enabled, const void* pixels, std::size_t pitch, Memory memory);
    Frame forced(const void* pixels, std::size_t pitch, Memory memory);
    void forced_into(std::uint16_t* dest, std::size_t stride, const void* pixels, std::size_t pitch,
                     Memory memory, bool preserve_margins = false);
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
