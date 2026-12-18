/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <psp2/ctrl.h>
#include <vita2d.h>
#include <array>
#include <cstdint>
#include "frontend_input.h"

namespace quick {
inline constexpr unsigned chord = SCE_CTRL_START | SCE_CTRL_SELECT;
inline constexpr std::array<unsigned, 12> physical{
    SCE_CTRL_CROSS, SCE_CTRL_CIRCLE, SCE_CTRL_START, SCE_CTRL_SELECT,
    SCE_CTRL_UP, SCE_CTRL_DOWN, SCE_CTRL_LEFT, SCE_CTRL_RIGHT,
    SCE_CTRL_LTRIGGER, SCE_CTRL_RTRIGGER, SCE_CTRL_SQUARE, SCE_CTRL_TRIANGLE
};

struct Settings {
    std::array<std::uint8_t, 12> mapping{0,1,2,3,4,5,6,7,8,9,10,11};
    std::uint8_t enhanced=1, fullscreen=1, linear=0, borders=1;
    std::uint8_t analog=1, deadzone=64, shortcuts=0, volume=100, mute=0, fps=0, diagnostics=1;
    std::uint8_t menu_style=0, motion=0;
    std::uint8_t startup_intro=1, menu_music=1, music_volume=42, menu_effects=1, effects_volume=55;
    std::uint8_t shader=0, gba_color=0, shader_intensity=100;
    std::uint8_t touchscreen=1, touch_shortcuts=1;
    std::uint8_t fast_speed=2, fast_audio=1, fast_volume=65;
    std::uint8_t fast_frameskip=0;
    bool valid() const;
};

class ChordInput {
public:
    unsigned update(unsigned raw, bool& toggle);
private:
    unsigned pending=0;
    bool consumed=false;
};

enum class Page { home, save, load, display, controls, audio, system, mapping, confirm, credits };
enum class Action { none, save, load, erase, restart, exit };
enum class Sound { none, navigate, confirm, cancel, pause };

struct Slot {
    bool occupied=false;
    std::uint64_t time=0;
    vita2d_texture* thumbnail=nullptr;
};

class Menu {
public:
    bool open=false;
    float position=0;
    Settings settings;
    std::array<Slot, 5> slots;
    bool dirty=false;
    bool busy=false;
    const char* status=nullptr;
    unsigned slot=0;
    bool init();
    void shutdown();
    void toggle();
    void animate(std::uint64_t now);
    Action input(unsigned pressed);
    Sound take_sound();
    void scroll_input(unsigned held,int stick);
    void draw();
    float slide() const;
    float integrated() const;
    void draw_preview(bool foreground, float x, float y, float w, float h) const;
    void draw_fps(float fps) const;
    void speed_indicator(bool enabled);
    void draw_speed() const;
    Action touch(const front::TouchEvent& event);
    void cancel_touch();
private:
    Page page=Page::home, previous=Page::home, outgoing=Page::home;
    Action confirmation=Action::none;
    unsigned row=0, outgoing_row=0, confirmation_row=0;
    struct Tween {
        float from=0, to=0;
        std::uint64_t start=0;
        unsigned duration=0;
        float value(std::uint64_t now) const;
        void set(float target, std::uint64_t now, unsigned time);
    };
    Tween selection, lift, style, switch_fill, slider_fill;
    Tween speed_badge;
    std::uint64_t last=0, page_start=0, confirm_start=0, toast_start=0;
    unsigned page_duration=0;
    float page_phase=0;
    bool page_back=false;
    Page switch_page=Page::home;
    unsigned switch_row=0;
    Sound sound=Sound::none;
    float credits_y=0, scroll_speed=0, scroll_target=0;
    bool touch_down=false, credits_drag=false, slider_drag=false;
    int touch_row=-1;
    Page touch_page=Page::home;
    float touch_last_y=0, credits_inertia=0;
    std::uint64_t touch_time=0;
    const char* current_status=nullptr;
    vita2d_texture* atlas=nullptr;
    vita2d_texture* gradient=nullptr;
    vita2d_texture* card=nullptr;
    struct Glyph { std::uint16_t x,y; std::uint8_t w,h; std::int8_t left,top; std::uint16_t advance; };
    std::array<std::array<Glyph,95>,7> glyphs{};
    enum Face { title, heading, label, compact, small, metadata, number };
    void text(Face face, float x, float y, unsigned color, const char* value, bool right=false) const;
    void panel_page(Page shown, float x, float alpha, float focus, float focus_lift, unsigned active) const;
    void draw_card(float x, float y, float w, float h, unsigned color) const;
    Action handle_input(unsigned pressed);
    unsigned duration(unsigned full) const;
    void go(Page next, bool back=false);
    static unsigned rows(Page shown);
    static int row_step(Page shown);
    static int row_height(Page shown);
    static float slider_offset(Page shown);
    static float slider_width(Page shown);
    struct Layout {
        float x, blend, distance, modal_x, modal_y, modal_w, modal_h;
    };
    struct HitBox {
        float x,y,w,h;
        bool contains(front::Point point) const {
            return point.x>=x && point.x<=x+w && point.y>=y && point.y<=y+h;
        }
    };
    HitBox footer(unsigned index) const;
    Layout layout() const;
    std::uint8_t* slider_value();
};
}
