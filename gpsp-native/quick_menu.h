/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <vector>
#include <psp2/ctrl.h>
#include <vita2d.h>
#include <array>
#include <cstdint>
#include "frontend_input.h"
#include "touch_shortcuts.h"
#include "auto_save_notice.h"
#include "gpu_boost.h"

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
    std::uint8_t startup_intro=1, menu_music=1, music_volume=100, menu_effects=1, effects_volume=100;
    std::uint8_t shader=0, gba_color=0, shader_intensity=100;
    std::uint8_t touchscreen=1, touch_shortcuts=1;
    std::uint8_t fast_speed=2, fast_audio=1, fast_volume=65;
    std::uint8_t fast_frameskip=0;
    std::uint8_t auto_resume=1; // Off / Ask on Startup / Automatic
    std::uint8_t auto_interval=5;
    front::TouchConfig touch;
    std::uint8_t auto_notifications=1;
    std::uint8_t gpu_boost=0; // Ask / Automatic / Off; appended for migration.
    std::uint8_t language=0; // Automatic ROM / eight manual language overrides.
    std::array<std::uint8_t,8> language_choices{}; // 0 unseen, 1 English, 2 native; shared by Standard/HQ.
    std::uint8_t confirmation_sound=0; // Original yes / Alternate confirm; append-only migration.
    std::uint8_t confirm_before_loading=1; // Numbered manual states only; append-only migration.
    bool needs_language_choice(unsigned detected) const { return detected>0 && detected<8 && !language_choices[detected]; }
    unsigned interface_language(unsigned detected) const { return language?language:detected<8 && language_choices[detected]==1?1:0; }
    bool valid() const;
    bool repair_touch();
};

class ChordInput {
public:
    unsigned update(unsigned raw, bool& toggle);
private:
    unsigned pending=0;
    bool consumed=false;
};

enum class Page { home, save, load, display, controls, audio, system, mapping, confirm, credits, touch };
enum class Action { none, save, load, erase, restart, exit, resume, start_normally, quick_save, quick_load };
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
    Slot resume_slot;
    void show_resume();
    bool show_language_choice();
    bool showing_language_choice() const;
    bool show_hq_warning();
    bool showing_hq_warning() const;
    float hq_warning_buttons() const;
    Action hq_warning_input(unsigned raw,const front::TouchEvent& event);
    void reset_hq_warning_input() { hq_armed=false; }
    bool showing_resume() const;
    bool dirty=false;
    bool busy=false;
    const char* status=nullptr;
    unsigned slot=0;
    bool init();
    void draw_startup_error(bool bios_error,unsigned crc,unsigned bytes) const;
    void shutdown();
    void toggle();
    void animate(std::uint64_t now);
    Action input(unsigned pressed);
    // Raw physical input is required here; START/SELECT gameplay pulses are delayed.
    bool capture_buttons(unsigned raw);
    unsigned shared_actions(unsigned action) const;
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
    void open_page(Page next);
    void confirm_quick_load();
    void manual_load_completed();
    bool ask_gpu_boost(int current,int recommended);
    int take_gpu_decision();
    void cancel_gpu_prompt();
    void notify(const char* message);
    void draw_feedback() const;
    void auto_save_started();
    void auto_save_finished(bool success);
    void draw_auto_save() const;
    float editor_blend() const;
    bool editor_transitioning() const;
private:
    Page page=Page::home, previous=Page::home, outgoing=Page::home;
    Action confirmation=Action::none;
    bool gpu_prompt=false,gpu_prompt_style=false,gpu_return_to_game=false;
    int gpu_current=0,gpu_recommended=0,gpu_answer=0;
    void finish_gpu_prompt(bool accepted);
    enum class MappingDialog { none, capture, conflict };
    MappingDialog mapping_dialog=MappingDialog::none;
    unsigned pending_button=0;
    bool capture_armed=false;
    void finish_mapping(bool assign);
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
    Tween resume_animation;
    bool resume_prompt=false;
    unsigned resume_choice=0;
    void draw_resume() const;
    void draw_language_choice() const;
    Tween language_animation;
    unsigned language_stage=0,language_row=1;
    std::uint64_t language_message_end=0;
    Tween hq_animation;
    bool hq_prompt=false,hq_seen=false,hq_armed=false;
    unsigned hq_row=0,hq_previous=0;
    void draw_hq_warning() const;
    float warning_paragraph(float y,const char* key,unsigned color,unsigned face=0,bool draw=true,float x=88,float width=784,float scale=1,bool credits=false) const;
    float credit_note_height() const;
    Tween editor_animation,layout_animation,icon_selection,icon_row;
    unsigned editor_zone=0,editor_gesture=1,editor_action=0,editor_section=0,old_layout=0;
    bool editor_testing=false;
    std::uint64_t gesture_demo=0;
    unsigned changed_layout=0,changed_zone=0,changed_gesture=0;
    std::uint64_t assignment_changed=0;
    front::AutoSaveNotice save_notice;
    front::ZoneGestures test_gestures;
    std::array<char,96> feedback{};
    std::uint64_t feedback_time=0;
    void draw_touch_editor() const;
    void editor_input(unsigned pressed);
    void editor_touch(const front::TouchEvent& event);
    void editor_layout(unsigned next);
    void editor_select();
    void validate_editor();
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
    vita2d_texture* unicode_atlas=nullptr;
    vita2d_texture* notice_atlas=nullptr;
    vita2d_texture* gradient=nullptr;
    vita2d_texture* card=nullptr;
    vita2d_texture* icons=nullptr;
    struct Glyph { std::uint16_t x,y; std::uint8_t w,h; std::int8_t left,top; std::uint16_t advance; };
    std::array<std::array<Glyph,95>,7> glyphs{};
    std::vector<std::uint32_t> unicode_codes;
    std::array<std::vector<Glyph>,7> unicode_glyphs;
    std::vector<std::uint32_t> notice_codes;
    std::array<std::vector<Glyph>,3> notice_glyphs;
    bool load_notice();
    const Glyph& notice_glyph(unsigned face,std::uint32_t code) const;
    float notice_measure(unsigned face,const char* value) const;
    void notice_text(unsigned face,float x,float y,unsigned color,const char* value,bool right=false,float scale=1) const;
    enum Face { title, heading, label, compact, small, metadata, number };
    bool load_unicode();
    const Glyph& glyph(Face face,std::uint32_t code) const;
    float measure(Face face,const char* value) const;
    void text(Face face, float x, float y, unsigned color, const char* value, bool right=false,float max_width=0) const;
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
