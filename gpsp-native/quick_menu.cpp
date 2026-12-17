/* SPDX-License-Identifier: GPL-2.0-only */
#include "quick_menu.h"
#include <algorithm>
#include <psp2/sysmodule.h>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace quick {
namespace {
constexpr auto cream=RGBA8(255,237,207,255), dim=RGBA8(225,183,166,255);
constexpr auto red=RGBA8(102,24,38,255), accent=RGBA8(181,64,70,255);
constexpr const char* names[]{"Cross","Circle","START","SELECT","Up","Down","Left","Right","L","R","Square","Triangle"};
constexpr const char* actions[]{"GBA A","GBA B","GBA START","GBA SELECT","Move up","Move down","Move left","Move right","GBA L","GBA R","Display mode","Screen scale"};
float ease(float t) { return t*t*(3-2*t); }
}

bool Settings::valid() const {
    unsigned used=0;
    for (auto key : mapping) {
        if (key>=physical.size() || (used & (1u<<key))) return false;
        used |= 1u<<key;
    }
    return enhanced<=1 && fullscreen<=1 && linear<=1 && borders<=1 && analog<=1 &&
        deadzone>=16 && deadzone<=112 && shortcuts<=2 && volume<=100 && mute<=1 && fps<=1 && diagnostics<=1;
}

unsigned ChordInput::update(unsigned raw, bool& toggle) {
    toggle=false;
    const auto pair=raw&chord;
    if (consumed) {
        if (!pair) consumed=false;
        return raw&~chord;
    }
    if (pair==chord && !forwarded) {
        consumed=true;
        pending=age=0;
        toggle=true;
        return raw&~chord;
    }
    if (!pair) {
        raw |= pending;
        pending=age=0;
        forwarded=false;
    } else if (!forwarded) {
        pending=pair;
        if (++age>=4) {
            pending=0;
            forwarded=true;
        } else raw &= ~chord;
    }
    return raw;
}

bool Menu::init() {
    sceSysmoduleLoadModule(SCE_SYSMODULE_PGF);
    font=vita2d_load_default_pgf();
    return font!=nullptr;
}
void Menu::shutdown() { if (font) vita2d_free_pgf(font); }
void Menu::toggle() { if (font && !busy) open=!open; }
float Menu::slide() const { return ease(position); }
void Menu::animate(std::uint64_t now) {
    const float dt=last ? std::min(1.0f, float(now-last)/225000) : 0;
    last=now;
    position=std::clamp(position+(open?dt:-dt),0.f,1.f);
    indicator+=(float(row)-indicator)*std::min(1.f,dt*4);
    page_offset*=std::max(0.f,1-dt*4);
    if (std::abs(page_offset)<0.5f) page_offset=0;
    const bool enabled=page==Page::display ? (row==0?settings.enhanced:row==1?settings.fullscreen:row==2?settings.linear:settings.borders) :
        page==Page::audio ? settings.mute : page==Page::controls ? (row==1?settings.analog:settings.shortcuts) : settings.fps;
    toggle_fill+=(float(enabled)-toggle_fill)*std::min(1.f,dt*4);
}
void Menu::go(Page next, bool back) {
    page=next;
    row=0;
    indicator=0;
    page_offset=back?-100:100;
    status=nullptr;
}
unsigned Menu::rows() const {
    switch(page) {
    case Page::home: return 8;
    case Page::save: case Page::load: case Page::system: case Page::controls: return 5;
    case Page::display: return 4;
    case Page::audio: case Page::confirm: return 2;
    case Page::mapping: return 12;
    }
    return 0;
}

Action Menu::input(unsigned pressed) {
    if (busy || !open) return Action::none;
    if (pressed&SCE_CTRL_CIRCLE) {
        if (page==Page::home) toggle();
        else if (page==Page::confirm) go(previous,true);
        else go(page==Page::mapping?Page::controls:Page::home,true);
        return Action::none;
    }
    if (pressed&SCE_CTRL_UP) row=(row+rows()-1)%rows();
    if (pressed&SCE_CTRL_DOWN) row=(row+1)%rows();
    const int direction=pressed&SCE_CTRL_LEFT?-1:1;
    const bool select=pressed&SCE_CTRL_CROSS;
    const auto confirm=[&](Action action) {
        previous=page;
        confirmation=action;
        go(Page::confirm);
        row=1;
    };
    if (page==Page::confirm && select) {
        const auto action=row==0?confirmation:Action::none;
        go(previous,true);
        return action;
    }
    if (page==Page::home && select) {
        const Page pages[]{Page::home,Page::save,Page::load,Page::display,Page::controls,Page::audio,Page::system};
        if (row==0) toggle();
        else if (row==7) confirm(Action::exit);
        else go(pages[row]);
        return Action::none;
    }
    if (page==Page::save || page==Page::load) {
        slot=row;
        if ((pressed&SCE_CTRL_SQUARE) && slots[slot].occupied) confirm(Action::erase);
        else if (select && page==Page::save) {
            if (!slots[slot].occupied) return Action::save;
            confirm(Action::save);
        } else if (select && slots[slot].occupied) return Action::load;
        return Action::none;
    }
    if (!(pressed&(SCE_CTRL_LEFT|SCE_CTRL_RIGHT|SCE_CTRL_CROSS))) return Action::none;
    switch(page) {
    case Page::display: {
        std::uint8_t* values[]{&settings.enhanced,&settings.fullscreen,&settings.linear,&settings.borders};
        *values[row]^=1; break;
    }
    case Page::controls:
        if (row==0) { if (select) go(Page::mapping); return Action::none; }
        if (row==1) settings.analog^=1;
        if (row==2) settings.deadzone=std::clamp(int(settings.deadzone)+direction*8,16,112);
        if (row==3) settings.shortcuts=(settings.shortcuts+3+direction)%3;
        if (row==4 && select) { Settings defaults; settings.mapping=defaults.mapping; settings.analog=1; settings.deadzone=64; settings.shortcuts=0; }
        break;
    case Page::mapping: {
        const auto next=(settings.mapping[row]+physical.size()+direction)%physical.size();
        auto other=std::find(settings.mapping.begin(),settings.mapping.end(),next);
        std::swap(*other,settings.mapping[row]); break;
    }
    case Page::audio:
        if (row==0) settings.volume=std::clamp(int(settings.volume)+direction*5,0,100);
        else settings.mute^=1;
        break;
    case Page::system:
        if (row==0 && select) { confirm(Action::restart); return Action::none; }
        if (row==1 && select) { confirm(Action::exit); return Action::none; }
        if (row==2) settings.fps^=1;
        if (row==3) settings.diagnostics^=1;
        if (row==4 && select) settings=Settings{};
        break;
    default: return Action::none;
    }
    dirty=true;
    return Action::none;
}

void Menu::draw() {
    if (position<=0) return;
    const float x=960-414*slide();
    vita2d_draw_rectangle(x-4,0,4,544,accent);
    vita2d_draw_rectangle(x,0,414,544,red);
    if (!font) return;
    vita2d_pgf_draw_text(font,int(x+26),52,cream,1.25f,"Mother 3");
    const char* titles[]{"Quick menu","Save state","Load state","Display","Controls","Audio","System","Button mappings","Confirm"};
    vita2d_pgf_draw_text(font,int(x+26),79,dim,.82f,titles[unsigned(page)]);
    const int step=page==Page::mapping?31:43;
    const float left=std::max(x+14,x+20+page_offset);
    vita2d_draw_rectangle(left,94+step*indicator,374,step-3,accent);
    for (unsigned i=0;i<rows();++i) {
        char label[92]{}, value[32]{};
        const char* text=label;
        switch(page) {
        case Page::home: {
            const char* labels[]{"Resume Game","Save State","Load State","Display","Controls","Audio","System","Exit Game"};
            text=labels[i]; break;
        }
        case Page::save: case Page::load: {
            const auto& item=slots[i];
            char date[36]="Empty";
            if (item.occupied && !item.time) std::snprintf(date,sizeof date,"Unreadable");
            if (item.occupied && item.time) {
                const auto time=static_cast<std::time_t>(item.time);
                if (const auto* stamp=std::localtime(&time)) std::strftime(date,sizeof date,"%Y-%m-%d %H:%M",stamp);
                if (item.thumbnail) vita2d_draw_texture_scale(item.thumbnail,left+281,96+i*step,1,1);
            }
            std::snprintf(label,sizeof label,"Slot %u   %s",i+1,date); break;
        }
        case Page::display: {
            const char* labels[]{"Display mode","Screen scale","Texture filter","Cinematic borders"};
            const char* options[]{settings.enhanced?"Enhanced":"Normal",settings.fullscreen?"Fullscreen":"3x",settings.linear?"Linear":"Nearest",settings.borders?"On":"Off"};
            text=labels[i]; std::snprintf(value,sizeof value,"%s",options[i]); break;
        }
        case Page::controls: {
            const char* labels[]{"Button mappings","Left stick movement","Deadzone","Right stick shortcuts","Restore controls"};
            text=labels[i];
            if (i==2) std::snprintf(value,sizeof value,"%u%%",settings.deadzone*100/128);
            if (i==1) std::snprintf(value,sizeof value,"%s",settings.analog?"On":"Off");
            if (i==3) std::snprintf(value,sizeof value,"%s",settings.shortcuts==0?"Off":settings.shortcuts==1?"Mode / Scale":"Scale / Mode");
            break;
        }
        case Page::mapping: text=actions[i]; std::snprintf(value,sizeof value,"%s",names[settings.mapping[i]]); break;
        case Page::audio:
            text=i?"Mute":"Volume";
            if (i) std::snprintf(value,sizeof value,"%s",settings.mute?"On":"Off");
            else std::snprintf(value,sizeof value,"%u%%",settings.volume);
            break;
        case Page::system: {
            const char* labels[]{"Restart Game","Exit Game","FPS display","Diagnostics","Restore defaults"};
            text=labels[i];
            if (i==2 || i==3) std::snprintf(value,sizeof value,"%s",(i==2?settings.fps:settings.diagnostics)?"On":"Off");
            break;
        }
        case Page::confirm:
            text=i?"Cancel":confirmation==Action::save?"Overwrite slot":confirmation==Action::erase?"Delete slot":confirmation==Action::restart?"Restart game":"Exit game";
            break;
        }
        vita2d_pgf_draw_text(font,int(left+10),116+step*i,cream,.84f,text);
        if (*value) vita2d_pgf_draw_text(font,int(left+247),116+step*i,dim,.78f,value);
    }
    const bool toggle_row=(page==Page::display && row==3)||(page==Page::controls && (row==1||row==3))||
                          (page==Page::audio && row==1)||(page==Page::system && row==2);
    if (toggle_row) {
        const float y=112+step*row;
        vita2d_draw_rectangle(left+328,y-6,33,10,red);
        vita2d_draw_fill_circle(left+334+21*toggle_fill,y-1,5,cream);
    }
    if (busy || status) vita2d_pgf_draw_text(font,int(x+26),488,cream,.82f,busy?"Working...":status);
    const float gx=x+32;
    vita2d_draw_line(gx-5,512,gx+5,522,cream);
    vita2d_draw_line(gx-5,522,gx+5,512,cream);
    vita2d_pgf_draw_text(font,int(gx+15),522,dim,.73f,"Select");
    vita2d_draw_fill_circle(gx+94,517,6,cream);
    vita2d_draw_fill_circle(gx+94,517,4,red);
    vita2d_pgf_draw_text(font,int(gx+106),522,dim,.73f,"Back");
    if (page==Page::save || page==Page::load) {
        vita2d_draw_rectangle(gx+185,512,10,10,cream);
        vita2d_draw_rectangle(gx+187,514,6,6,red);
        vita2d_pgf_draw_text(font,int(gx+202),522,dim,.73f,"Delete slot");
    }
}
void Menu::draw_fps(float fps) const {
    if (font && settings.fps) vita2d_pgf_draw_textf(font,14,22,cream,.75f,"%.1f FPS",fps);
}
}
