/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <psp2/ctrl.h>
#include <vita2d.h>
#include <array>
#include <cstdint>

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
    bool valid() const;
};

class ChordInput {
public:
    unsigned update(unsigned raw, bool& toggle);
private:
    unsigned pending=0, age=0;
    bool consumed=false, forwarded=false;
};

enum class Page { home, save, load, display, controls, audio, system, mapping, confirm };
enum class Action { none, save, load, erase, restart, exit };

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
    void draw();
    float slide() const;
    void draw_fps(float fps) const;
private:
    Page page=Page::home, previous=Page::home;
    Action confirmation=Action::none;
    unsigned row=0;
    float indicator=0, page_offset=0, toggle_fill=0;
    std::uint64_t last=0;
    vita2d_pgf* font=nullptr;
    void go(Page next, bool back=false);
    unsigned rows() const;
};
}
