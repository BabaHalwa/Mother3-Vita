/* SPDX-License-Identifier: GPL-2.0-only */
#include "quick_menu.h"
#include <algorithm>
#include <zlib.h>
#include <cstring>
#include <vector>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace quick {
namespace {
constexpr auto deep=RGBA8(80,21,32,255), burgundy=RGBA8(121,28,48,255);
constexpr auto berry=RGBA8(173,53,71,255), cream=RGBA8(255,237,204,255);
constexpr auto rose=RGBA8(234,190,176,255), sunflower=RGBA8(232,188,70,255);
constexpr auto shadow=RGBA8(50,14,23,255);
constexpr const char* titles[]{"Quick menu","Save State","Load State","Display","Controls","Audio","System","Button mappings","Confirm","Credits"};
constexpr const char* shaders[]{"Off","LCD3x","zFast LCD","Sharp Bilinear","Scale2x","xBR 2x Fast","Bicubic","CRT Easymode"};
struct CreditLine { const char* text; bool heading=false; };
constexpr CreditLine credits[]{
    {"VITA ADAPTATION",true},{"BabaHalwa"},{"Development, interface, enhancements,"},{"menu music and sound effects"},
    {"ORIGINAL GAME",true},{"Shigesato Itoi"},{"Nobuhiro Imagawa"},{"Shogo Sakai"},{"Nintendo"},{"HAL Laboratory"},{"Brownie Brown"},{"Original Mother 3 development team"},
    {"EMULATION",true},{"gpSP"},{"Exophase"},{"notaz"},{"davidgfnet"},{"gpSP and Libretro contributors"},
    {"WIDESCREEN RESEARCH",true},{"josiahg2502-glitch"},{"Mother3Recomp contributors"},
    {"ENGLISH TRANSLATION",true},{"Clyde \"Tomato\" Mandelin"},{"JeffMan"},{"Chewy"},{"Lorenzooone"},{"Mother 3 Fan Translation Team"},
    {"TOOLS AND LIBRARIES",true},{"xerpi / libvita2d"},{"VitaSDK contributors"},{"Libretro / RetroArch contributors"},{"Vita audio playback reference"},
    {"SPECIAL THANKS",true},{"Matthew Stanley (mstan)"},{"GBARecomp and early experiments"},{"My best friend Deebs"},
    {"STARTUP MUSIC",true},{"Landscapes / Ian Aisling"},{"Music provided by Uppbeat"},
    {"TYPOGRAPHY",true},{"Fredoka"},{"Pixelify Sans"}
};
constexpr float credits_length() {
    float height=0;
    for (const auto& line:credits) height+=line.heading?36:26;
    return height-36;
}
constexpr const char* names[]{"Cross","Circle","START","SELECT","Up","Down","Left","Right","L","R","Square","Triangle"};
constexpr const char* actions[]{"GBA A","GBA B","GBA START","GBA SELECT","Move up","Move down","Move left","Move right","GBA L","GBA R","Display mode","Screen scale"};
float ease(float t) { return t*t*(3-2*t); }
float entering(float t) { const float rest=1-t; return 1-rest*rest*rest; }
unsigned opacity(unsigned color,float alpha) {
    return (color&0xffffffu)|(unsigned(255*std::clamp(alpha,0.f,1.f))<<24);
}
float progress(std::uint64_t now,std::uint64_t start,unsigned time) {
    return time?std::min(1.f,float(now-start)/time):1.f;
}
float page_blend(float phase,bool back) { return back?phase*phase*phase:entering(phase); }
}

bool Settings::valid() const {
    unsigned used=0;
    for (auto key : mapping) {
        if (key>=physical.size() || (used & (1u<<key))) return false;
        used |= 1u<<key;
    }
    return enhanced<=1 && fullscreen<=1 && linear<=1 && borders<=1 && analog<=1 &&
        deadzone>=16 && deadzone<=112 && shortcuts<=2 && volume<=100 && mute<=1 && fps<=1 && diagnostics<=1 &&
        menu_style<=1 && motion<=2 && startup_intro<=1 && menu_music<=1 && menu_effects<=1 &&
        music_volume<=100 && effects_volume<=100 && shader<8 && gba_color<=1 && shader_intensity<=100 &&
        touchscreen<=1 && touch_shortcuts<=1 && fast_speed>=2 && fast_speed<=5 &&
        fast_audio<=1 && fast_volume<=100 && fast_frameskip<=2;
}

unsigned ChordInput::update(unsigned raw, bool& toggle) {
    toggle=false;
    const auto pair=raw&chord;
    if (consumed) {
        if (!pair) consumed=false;
        return raw&~chord;
    }
    if (pair==chord) {
        consumed=true;
        pending=0;
        toggle=true;
        return raw&~chord;
    }
    const auto released=pending&~pair;
    pending=pair;
    return (raw&~chord)|released;
}

bool Menu::init() {
    constexpr unsigned size=768;
    static_assert(sizeof(Glyph)==10);
    std::FILE* file=std::fopen("app0:fonts/strawberry.bin","rb");
    if (!file) return false;
    std::vector<unsigned char> compressed(96*1024);
    const bool metrics=std::fread(glyphs.data(),sizeof glyphs,1,file)==1;
    const auto bytes=std::fread(compressed.data(),1,compressed.size(),file);
    const bool complete=std::feof(file) && !std::ferror(file);
    std::fclose(file);
    std::vector<unsigned char> pixels(size*size);
    uLongf length=pixels.size();
    if (!metrics || !complete || uncompress(pixels.data(),&length,compressed.data(),bytes)!=Z_OK ||
        length!=pixels.size()) return false;
    atlas=vita2d_create_empty_texture(size,size);
    gradient=vita2d_create_empty_texture(128,4);
    card=vita2d_create_empty_texture(362,42);
    if (!atlas || !gradient || !card) { shutdown(); return false; }
    const auto fill=[](vita2d_texture* tex,unsigned w,unsigned h,auto pixel) {
        auto* data=static_cast<unsigned*>(vita2d_texture_get_datap(tex));
        const auto stride=vita2d_texture_get_stride(tex)/sizeof(unsigned);
        for (unsigned y=0;y<h;++y)
            for (unsigned x=0;x<w;++x) data[y*stride+x]=pixel(x,y);
        vita2d_texture_set_filters(tex,SCE_GXM_TEXTURE_FILTER_LINEAR,SCE_GXM_TEXTURE_FILTER_LINEAR);
    };
    fill(atlas,size,size,[&](unsigned x,unsigned y) { return RGBA8(255,255,255,pixels[y*size+x]); });
    fill(gradient,128,4,[](unsigned x,unsigned) {
        return RGBA8(121+52*x/127,28+25*x/127,48+23*x/127,255);
    });
    fill(card,362,42,[](unsigned x,unsigned y) {
        const float a=std::max(9.5f-std::min(x,361-x),0.f);
        const float b=std::max(9.5f-std::min(y,41-y),0.f);
        return RGBA8(255,255,255,unsigned(255*std::clamp(10.f-std::sqrt(a*a+b*b),0.f,1.f)));
    });
    style.to=style.from=settings.menu_style==0;
    return true;
}

void Menu::shutdown() {
    for (auto* texture : {atlas,gradient,card}) if (texture) vita2d_free_texture(texture);
    atlas=gradient=card=nullptr;
}

void Menu::toggle() {
    if (!atlas || busy) return;
    open=!open;
    sound=open?Sound::pause:Sound::cancel;
}
Sound Menu::take_sound() {
    const auto event=sound;
    sound=Sound::none;
    return event;
}

void Menu::scroll_input(unsigned held,int stick) {
    if (credits_drag) return;
    constexpr float automatic=28;
    if (held&SCE_CTRL_UP) scroll_target=-195;
    else if (held&SCE_CTRL_DOWN) scroll_target=195;
    else if (std::abs(stick)>settings.deadzone)
        scroll_target=stick*1.65f;
    else scroll_target=settings.motion==2?0:automatic;
    if (held&(SCE_CTRL_UP|SCE_CTRL_DOWN) || std::abs(stick)>settings.deadzone) credits_inertia=0;
}
float Menu::slide() const { return entering(position); }
float Menu::integrated() const { return ease(position)*style.value(last); }

float Menu::Tween::value(std::uint64_t now) const {
    if (!duration || now>=start+duration) return to;
    return from+(to-from)*ease(float(now-start)/duration);
}

void Menu::Tween::set(float target,std::uint64_t now,unsigned time) {
    if (to==target && (time || !duration)) return;
    from=value(now);
    to=target;
    start=now;
    duration=time;
}

unsigned Menu::duration(unsigned full) const {
    return settings.motion==0?full:settings.motion==1?full/2:0;
}

void Menu::animate(std::uint64_t now) {
    const unsigned time=duration(open?240000:200000);
    const float dt=last && time ? std::min(1.f,float(now-last)/time) : 0;
    const float seconds=last?std::min(.1f,float(now-last)/1000000):0;
    position=time?std::clamp(position+(open?dt:-dt),0.f,1.f):float(open);
    last=now;
    style.set(settings.menu_style==0,last,duration(180000));
    selection.set(float(row),last,duration(90000));
    lift.set(float(row),last,duration(120000));
    const bool enabled=page==Page::display && row==3 ? settings.borders :
        page==Page::display && row==7 ? settings.gba_color :
        page==Page::audio && row==1 ? settings.menu_music :
        page==Page::audio && row==3 ? settings.menu_effects :
        page==Page::controls && row==1 ? settings.analog :
        page==Page::controls && row==5 ? settings.touchscreen :
        page==Page::controls && row==6 ? settings.touch_shortcuts :
        page==Page::system && row==2 ? settings.fps :
        page==Page::system && row==3 ? settings.diagnostics : page==Page::system && row==4 && settings.startup_intro;
    const bool same_switch=switch_page==page && switch_row==row;
    switch_fill.set(enabled,last,same_switch?duration(140000):0);
    const float level=page==Page::display?settings.shader_intensity/100.f:
        page==Page::controls?(settings.deadzone-16)/96.f:
        (row==2?settings.music_volume:row==4?settings.effects_volume:row==6?settings.fast_volume:
         settings.mute?0:settings.volume)/100.f;
    slider_fill.set(level,last,same_switch?duration(140000):0);
    switch_page=page;
    switch_row=row;
    if (page==Page::credits && open) {
        if (!credits_drag) {
            scroll_speed+=(scroll_target-scroll_speed)*std::min(1.f,seconds*12);
            const bool inertial=std::abs(credits_inertia)>1;
            credits_y=std::clamp(credits_y+seconds*(inertial?credits_inertia:scroll_speed),0.f,credits_length()-315.f);
            credits_inertia*=std::exp(-seconds*6);
        }
    }
    if (status!=current_status) {
        current_status=status;
        toast_start=last;
    }
    if (settings.motion==2) page_duration=0;
}

void Menu::go(Page next, bool back) {
    cancel_touch();
    const bool modal=next==Page::confirm || page==Page::confirm;
    const auto time=duration(modal?150000:back?160000:180000);
    const float current=std::min(1.f,page_phase+progress(last,page_start,page_duration));
    const bool reverse=next==outgoing && current<1 && page_back!=back;
    const float blend=1-page_blend(current,page_back);
    page_phase=reverse?(back?std::cbrt(blend):1-std::cbrt(1-blend)):0;
    const unsigned return_row=reverse?outgoing_row:0;
    outgoing=page;
    outgoing_row=row;
    page_back=back;
    page_start=last;
    page_duration=time;
    page=next;
    if (next==Page::credits) credits_y=scroll_speed=scroll_target=0;
    row=next==Page::confirm?1:return_row;
    selection.set(row,last,0);
    lift.set(row,last,0);
    status=nullptr;
}

unsigned Menu::rows(Page shown) {
    switch(shown) {
    case Page::home: return 9;
    case Page::save: case Page::load: return 5;
    case Page::controls: case Page::audio: return 7;
    case Page::system: return 8;
    case Page::display: return 9;
    case Page::confirm: return 2;
    case Page::mapping: return 12;
    case Page::credits: return 0;
    }
    return 0;
}

Action Menu::input(unsigned pressed) {
    if (busy || !open || !pressed) return Action::none;
    const auto old_page=page;
    const auto old_row=row;
    const auto old_settings=settings;
    const auto action=handle_input(pressed);
    const bool cancel=pressed&SCE_CTRL_CIRCLE || !open ||
        (old_page==Page::confirm && page!=old_page && action==Action::none);
    if (cancel) sound=Sound::cancel;
    else if (action!=Action::none || page!=old_page ||
             std::memcmp(&old_settings,&settings,sizeof settings)) sound=Sound::confirm;
    else if (row!=old_row) sound=Sound::navigate;
    return action;
}

Action Menu::handle_input(unsigned pressed) {
    if (pressed&SCE_CTRL_CIRCLE) {
        if (page==Page::home) toggle();
        else if (page==Page::confirm) { go(previous,true); row=confirmation_row; selection.set(row,last,0); }
        else go(page==Page::mapping?Page::controls:Page::home,true);
        return Action::none;
    }
    if (page==Page::credits) return Action::none;
    if (pressed&SCE_CTRL_UP) row=(row+rows(page)-1)%rows(page);
    if (pressed&SCE_CTRL_DOWN) row=(row+1)%rows(page);
    const int direction=pressed&SCE_CTRL_LEFT?-1:1;
    const bool select=pressed&SCE_CTRL_CROSS;
    if (select && row<rows(page)) confirm_start=last;
    const auto confirm=[&](Action action) {
        previous=page;
        confirmation_row=row;
        confirmation=action;
        go(Page::confirm);
    };
    if (page==Page::confirm && select) {
        const auto action=row==0?confirmation:Action::none;
        go(previous,true);
        row=confirmation_row;
        selection.set(row,last,0);
        return action;
    }
    if (page==Page::home && select) {
        const Page pages[]{Page::home,Page::save,Page::load,Page::display,Page::controls,Page::audio,Page::system,Page::credits};
        if (row==0) toggle();
        else if (row==8) confirm(Action::exit);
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
        if (row<4) *values[row]^=1;
        else if (row==4) settings.menu_style^=1;
        else if (row==5) settings.motion=(settings.motion+3+direction)%3;
        else if (row==6) settings.shader=(settings.shader+8+direction)%8;
        else if (row==7) settings.gba_color^=1;
        else settings.shader_intensity=std::clamp(int(settings.shader_intensity)+5*direction,0,100);
        break;
    }
    case Page::controls:
        if (row==0) { if (select) go(Page::mapping); return Action::none; }
        if (row==1) settings.analog^=1;
        if (row==2) settings.deadzone=std::clamp(int(settings.deadzone)+direction*8,16,112);
        if (row==3) settings.shortcuts=(settings.shortcuts+3+direction)%3;
        if (row==4 && select) { Settings defaults; settings.mapping=defaults.mapping; settings.analog=1; settings.deadzone=64; settings.shortcuts=0; }
        if (row==5) settings.touchscreen^=1;
        if (row==6) settings.touch_shortcuts^=1;
        break;
    case Page::mapping: {
        const auto next=(settings.mapping[row]+physical.size()+direction)%physical.size();
        auto other=std::find(settings.mapping.begin(),settings.mapping.end(),next);
        std::swap(*other,settings.mapping[row]); break;
    }
    case Page::audio: {
        if (row==1) settings.menu_music^=1;
        else if (row==3) settings.menu_effects^=1;
        else if (row==5) settings.fast_audio^=1;
        else {
            auto& gain=row==0?settings.volume:row==2?settings.music_volume:
                row==6?settings.fast_volume:settings.effects_volume;
            if (row==0 && settings.mute) { settings.mute=0; gain=0; }
            gain=std::clamp(int(gain)+direction*5,0,100);
        }
        break;
    }
    case Page::system:
        if (row==0 && select) { confirm(Action::restart); return Action::none; }
        if (row==1 && select) { confirm(Action::exit); return Action::none; }
        if (row==2) settings.fps^=1;
        if (row==3) settings.diagnostics^=1;
        if (row==4) settings.startup_intro^=1;
        if (row==5 && select) settings=Settings{};
        if (row==6) settings.fast_speed=2+(settings.fast_speed-2+4+direction)%4;
        if (row==7) settings.fast_frameskip=(settings.fast_frameskip+3+direction)%3;
        break;
    default: return Action::none;
    }
    dirty=true;
    return Action::none;
}


void Menu::text(Face face,float x,float y,unsigned color,const char* value,bool right) const {
    if (!atlas || !(color>>24)) return;
    const auto& set=glyphs[face];
    const auto lookup=[&](char c) -> const Glyph& { return set[c>=32 && c<=126?c-32:'?'-32]; };
    if (right)
        for (const char* c=value;*c;++c) x-=lookup(*c).advance/64.f;
    for (const char* c=value;*c;++c) {
        const auto& g=lookup(*c);
        if (g.w && g.h)
            vita2d_draw_texture_tint_part(atlas,std::round(x+g.left),std::round(y+g.top),g.x,g.y,g.w,g.h,color);
        x+=g.advance/64.f;
    }
}

void Menu::draw_card(float x,float y,float w,float h,unsigned color) const {
    if (h<=45) {
        vita2d_draw_texture_tint_scale(card,x,y,w/362,h/42,color);
        return;
    }
    constexpr float edge=11;
    vita2d_draw_texture_tint_part_scale(card,x,y,0,0,362,edge,w/362,1,color);
    vita2d_draw_rectangle(x,y+edge,w,h-2*edge,color);
    vita2d_draw_texture_tint_part_scale(card,x,y+h-edge,0,42-edge,362,edge,w/362,1,color);
}

void Menu::draw_preview(bool foreground,float x,float y,float w,float h) const {
    const float t=integrated();
    if (t<=0) return;
    if (!foreground) {
        vita2d_draw_rectangle(0,0,960,544,opacity(deep,std::min(1.f,t*2)));
        vita2d_draw_rectangle(x+5,y+6,w+2,h+2,opacity(shadow,t));
        vita2d_draw_rectangle(x-2,y-2,w+4,h+4,opacity(cream,t));
        return;
    }
    const float a=ease(std::clamp((t-.35f)/.65f,0.f,1.f));
    text(title,27,64,opacity(cream,a),"Mother 3");
    text(small,30,95,opacity(rose,a),"Take a little break.");
    vita2d_draw_rectangle(30,443,3,11,opacity(sunflower,a));
    vita2d_draw_rectangle(36,443,3,11,opacity(sunflower,a));
    text(metadata,47,456,opacity(sunflower,a),"PAUSED");
}

namespace {
void vita_glyph(unsigned key,float x,float y,unsigned color) {
    const auto edge=[&](float a,float b,float c,float d) { vita2d_draw_line(x+a,y+b,x+c,y+d,color); };
    if (key==0) { edge(-5,-5,5,5); edge(5,-5,-5,5); }
    else if (key==1) {
        constexpr float p[][2]{{-3,-5},{3,-5},{5,-3},{5,3},{3,5},{-3,5},{-5,3},{-5,-3}};
        for (unsigned i=0;i<8;++i)
            edge(p[i][0],p[i][1],p[(i+1)%8][0],p[(i+1)%8][1]);
    } else if (key==10) { edge(-5,-5,5,-5); edge(5,-5,5,5); edge(5,5,-5,5); edge(-5,5,-5,-5); }
    else if (key==11) { edge(0,-6,6,5); edge(6,5,-6,5); edge(-6,5,0,-6); }
    else if (key>=4 && key<=7) {
        const float dx=key==6?-1:float(key==7), dy=key==4?-1:float(key==5);
        edge(-5*dx,-5*dy,5*dx,5*dy);
        edge(5*dx,5*dy,dy,-dx);
        edge(5*dx,5*dy,-dy,dx);
    }
}

void category(unsigned item,float x,float y,unsigned color) {
    const auto edge=[&](float a,float b,float c,float d) { vita2d_draw_line(x+a,y+b,x+c,y+d,color); };
    switch(item) {
    case 0: edge(-4,-6,5,0); edge(5,0,-4,6); edge(-4,6,-4,-6); break;
    case 1: case 2: {
        const int d=item==1?1:-1;
        edge(0,-6*d,0,3*d); edge(-4,-d,0,3*d); edge(4,-d,0,3*d); edge(-6,6,6,6); break;
    }
    case 3: edge(-6,-5,6,-5); edge(6,-5,6,4); edge(6,4,-6,4); edge(-6,4,-6,-5); break;
    case 4: edge(-5,0,5,0); edge(0,-5,0,5); break;
    case 5: edge(3,-6,3,4); edge(3,-6,7,-4); vita2d_draw_fill_circle(x,y+4,3,color); break;
    case 6: edge(-6,-4,6,-4); edge(-6,0,6,0); edge(-6,4,6,4); break;
    case 7: edge(-5,-6,5,-6); edge(-5,-6,-5,6); edge(-5,6,5,6); edge(5,6,5,-6);
        edge(-2,-2,2,-2); edge(-2,2,2,2); break;
    default: edge(-6,-6,-6,6); edge(-6,-6,3,-6); edge(-2,0,7,0); edge(3,-4,7,0); edge(3,4,7,0); break;
    }
}
}

void Menu::panel_page(Page shown,float x,float alpha,float focus,float focus_lift,unsigned active) const {
    if (alpha<=0) return;
    const auto tint=[&](unsigned c) { return opacity(c,alpha); };
    const int step=row_step(shown);
    const int h=row_height(shown);
    const float left=x+26;
    const float y=88+step*focus;
    const float press=progress(last,confirm_start,duration(100000));
    const float feedback=confirm_start && press<1?std::sin(press*3.14159265f):0;
    const float inset=settings.motion==0?3*feedback:0;
    text(heading,left,60,tint(cream),titles[unsigned(shown)]);
    vita2d_draw_rectangle(left,77,362,1,tint(rose));
    if (shown==Page::credits) {
        float baseline=92-credits_y;
        for (const auto& line:credits) {
            baseline+=line.heading?36:26;
            if (baseline<108 || baseline>485) continue;
            const float fade=std::min({1.f,(baseline-108)/19,(485-baseline)/19});
            text(line.heading?compact:small,left,baseline,opacity(line.heading?sunflower:cream,alpha*fade),line.text);
        }
        return;
    }
    draw_card(left+2+inset,y+4,362-2*inset,h,tint(shadow));
    draw_card(left+inset,y+inset*.5f,362-2*inset,h-inset,tint(cream));
    for (unsigned i=0;i<rows(shown);++i) {
        char value[36]{};
        const char* label_text=nullptr;
        float slider=-1;
        int toggle=-1;
        const float top=88+step*i;
        const float highlight=std::max(0.f,1-std::abs(focus-i));
        const bool focused=highlight>=.5f;
        const auto primary=tint(focused?deep:cream), secondary=tint(focused?burgundy:rose);
        switch(shown) {
        case Page::home: {
            constexpr const char* labels[]{"Resume Game","Save State","Load State","Display","Controls","Audio","System","Credits","Exit Game"};
            label_text=labels[i];
            category(i,left+18,top+21,primary);
            if (focused) {
                const float p=left+335;
                for (unsigned j=0;j<9;++j)
                    vita2d_draw_rectangle(p+j,top+14+j*.75f,1,14-j*1.5f,tint(berry));
            }
            break;
        }
        case Page::save: case Page::load: {
            const auto& item=slots[i];
            const float raised=top-std::max(0.f,1-std::abs(focus_lift-i))*(settings.motion==0?3:0);
            char date[36]="Empty";
            if (item.occupied) std::snprintf(date,sizeof date,"Unreadable");
            if (item.time) {
                const auto time=static_cast<std::time_t>(item.time);
                if (const auto* stamp=std::localtime(&time)) std::strftime(date,sizeof date,"%Y-%m-%d %H:%M",stamp);
            }
            std::snprintf(value,sizeof value,"%02u",i+1);
            text(number,left+13,raised+39,primary,value);
            text(label,left+58,raised+28,primary,item.occupied?"Saved game":"Empty slot");
            if (item.occupied) text(metadata,left+58,raised+51,secondary,date);
            const float px=left+278, py=raised+9;
            vita2d_draw_rectangle(px-2,py-2,64,44,secondary);
            vita2d_draw_rectangle(px,py,60,40,tint(deep));
            if (item.thumbnail)
                vita2d_draw_texture_tint(item.thumbnail,px,py,tint(RGBA8(255,255,255,255)));
            else text(metadata,px+26,py+26,tint(rose),"-");
            continue;
        }
        case Page::display: {
            constexpr const char* labels[]{"Display mode","Screen scale","Texture filter","Cinematic borders","Menu Style","Motion Effects",
                "Shader","GBA Color Correction","Shader Intensity"};
            constexpr const char* motion[]{"Full","Reduced","Off"};
            const char* options[]{settings.enhanced?"Enhanced":"Normal",settings.fullscreen?"Fullscreen":"3x",
                settings.linear?"Linear":"Nearest","",settings.menu_style?"Overlay":"Integrated",motion[settings.motion],
                shaders[settings.shader],"",""};
            label_text=labels[i]; std::snprintf(value,sizeof value,"%s",options[i]);
            if (i==3) toggle=settings.borders;
            if (i==7) toggle=settings.gba_color;
            if (i==8) {
                slider=settings.shader_intensity/100.f;
                std::snprintf(value,sizeof value,"%u%%",unsigned(settings.shader_intensity));
            }
            break;
        }
        case Page::controls: {
            constexpr const char* labels[]{"Button mappings","Left stick movement","Deadzone","Right stick shortcuts","Restore controls",
                "Touchscreen controls","Gameplay touch shortcuts"};
            label_text=labels[i];
            if (i==1) toggle=settings.analog;
            if (i==2) {
                std::snprintf(value,sizeof value,"%u%%",settings.deadzone*100/128);
                slider=(settings.deadzone-16)/96.f;
            }
            if (i==3) std::snprintf(value,sizeof value,"%s",settings.shortcuts==0?"Off":settings.shortcuts==1?"Mode / Scale":"Scale / Mode");
            if (i==5) toggle=settings.touchscreen;
            if (i==6) toggle=settings.touch_shortcuts;
            break;
        }
        case Page::mapping: {
            label_text=actions[i];
            const auto key=settings.mapping[i];
            if ((key>=2 && key<=3) || (key>=8 && key<=9))
                std::snprintf(value,sizeof value,"%s",names[key]);
            else vita_glyph(key,left+338,top+15,primary);
            break;
        }
        case Page::audio: {
            constexpr const char* labels[]{"Game Volume","Menu Music","Menu Music Volume","Menu Sound Effects","Sound Effects Volume",
                "Fast-forward Audio","Fast-forward Volume"};
            label_text=labels[i];
            if (i==1 || i==3) toggle=i==1?settings.menu_music:settings.menu_effects;
            else if (i==5) std::snprintf(value,sizeof value,"%s",settings.fast_audio?"Accelerated":"Muted");
            else {
                const unsigned gain=i==2?settings.music_volume:i==4?settings.effects_volume:
                    i==6?settings.fast_volume:settings.mute?0:settings.volume;
                std::snprintf(value,sizeof value,"%u%%",gain);
                slider=gain/100.f;
            }
            break;
        }
        case Page::system: {
            constexpr const char* labels[]{"Restart Game","Exit Game","FPS display","Diagnostics","Startup Intro","Restore defaults",
                "Fast-forward Speed","Fast-forward Frameskip"};
            label_text=labels[i];
            if (i==2) toggle=settings.fps;
            if (i==3) toggle=settings.diagnostics;
            if (i==4) toggle=settings.startup_intro;
            if (i==6) std::snprintf(value,sizeof value,"%ux",unsigned(settings.fast_speed));
            if (i==7) {
                constexpr const char* modes[]{"Automatic","Aggressive","Off"};
                std::snprintf(value,sizeof value,"%s",modes[settings.fast_frameskip]);
            }
            break;
        }
        case Page::confirm: case Page::credits: return;
        }
        const float baseline=top+(shown==Page::mapping?23:29);
        text(shown==Page::home?label:compact,left+(shown==Page::home?38:14),baseline,primary,label_text);
        if (*value) text(shown==Page::mapping?metadata:small,left+346,baseline,secondary,value,true);
        if (toggle>=0) {
            const float p=shown==page && active==i?switch_fill.value(last):float(toggle);
            draw_card(left+297,top+13,48,17,tint(focused?rose:deep));
            vita2d_draw_fill_circle(left+306+p*30,top+21,6,tint(focused?burgundy:sunflower));
        }
        if (slider>=0) {
            if (shown==page && active==i) slider=slider_fill.value(last);
            const float start=x+slider_offset(shown);
            const float width=slider_width(shown);
            vita2d_draw_rectangle(start,top+21,width,3,tint(focused?rose:deep));
            vita2d_draw_rectangle(start,top+21,width*slider,3,tint(focused?berry:sunflower));
            vita2d_draw_fill_circle(start+width*slider,top+22,4,secondary);
        }
    }
}

void Menu::draw() {
    if (position<=0 || !atlas) return;
    const auto geometry=layout();
    const float x=geometry.x;
    vita2d_draw_rectangle(x-3,0,3,544,shadow);
    vita2d_draw_texture_scale(gradient,x,0,412.f/128,136);
    const float t=std::min(1.f,page_phase+progress(last,page_start,page_duration));
    const float blend=geometry.blend;
    const float travel=settings.motion==0?80:0;
    const bool clipped=t<1 && travel>0 && page!=Page::confirm && outgoing!=Page::confirm;
    if (clipped) {
        if (!vita2d_get_clipping_enabled()) vita2d_enable_clipping();
        vita2d_set_clip_rectangle(int(x),0,960,544);
    }
    const float distance=geometry.distance;
    const float focus=selection.value(last);
    if (page==Page::confirm || (outgoing==Page::confirm && t<1)) {
        const bool opening=page==Page::confirm;
        const float a=opening?blend:1-blend;
        panel_page(previous,x,1,confirmation_row,confirmation_row,confirmation_row);
        vita2d_draw_rectangle(x,0,412,544,opacity(deep,a*.68f));
        const float w=geometry.modal_w,h=geometry.modal_h;
        const float left=geometry.modal_x,top=geometry.modal_y;
        draw_card(left+3,top+5,w,h,opacity(shadow,a));
        draw_card(left,top,w,h,opacity(cream,a));
        const char* verb=confirmation==Action::save?"Overwrite slot?":confirmation==Action::erase?"Delete slot?":
            confirmation==Action::restart?"Restart game?":"Exit game?";
        const char* note=confirmation==Action::save?"This replaces the current state.":confirmation==Action::erase?
            "This removes the saved state.":confirmation==Action::restart?"Unsaved progress will be lost.":"Your battery save will be kept.";
        text(heading,left+20,top+43,opacity(deep,a),verb);
        text(small,left+20,top+73,opacity(burgundy,a),note);
        const float pick=opening?focus:0;
        draw_card(left+13,top+89+pick*48,w-26,42,opacity(burgundy,a));
        text(label,left+27,top+118,opacity(pick<.5f?cream:deep,a),"Confirm");
        text(label,left+27,top+166,opacity(pick>=.5f?cream:deep,a),"Cancel");
    } else {
        if (t<1) panel_page(outgoing,x-distance*blend,1-blend,outgoing_row,outgoing_row,outgoing_row);
        panel_page(page,x+distance*(1-blend),blend,focus,lift.value(last),row);
    }

    const bool toast=status && last-toast_start<2700000;
    if (page==Page::home && !busy && !toast) {
        constexpr const char* tips[]{"Return to your game","Capture your progress","Return to a saved moment",
            "Adjust the picture and menu","Make the buttons yours","Mix game and menu audio","Manage the application","Meet the people behind it","Close Mother 3"};
        text(small,x+26,490,rose,tips[row]);
    }
    if (busy || toast) {
        const bool success=status && std::strcmp(status,"Complete")==0;
        const float a=busy?1:entering(progress(last,toast_start,duration(180000)));
        const float shake=settings.motion==0 && !busy && !success
            ? std::sin(progress(last,toast_start,160000)*19.f)*4*(1-progress(last,toast_start,160000)) : 0;
        const float left=x+26+shake+(settings.motion==0?12*(1-a):0);
        draw_card(left,461,362,35,opacity(deep,a));
        text(small,left+11,485,opacity(success?sunflower:cream,a),busy?"Working...":status);
    }
    const float gx=footer(0).x+6;
    if (page==Page::credits) {
        vita_glyph(4,gx,515,cream);
        text(small,gx+17,524,cream,"Scroll");
    } else {
        vita_glyph(0,gx,518,cream);
        text(small,gx+17,524,cream,"Select");
    }
    vita_glyph(1,footer(1).x+12,518,cream);
    text(small,footer(1).x+29,524,cream,"Back");
    if (page==Page::save || page==Page::load) {
        vita_glyph(10,footer(2).x+9,518,cream);
        text(small,footer(2).x+26,524,cream,"Delete slot");
    }
    if (clipped) vita2d_disable_clipping();
}

void Menu::draw_fps(float fps) const {
    if (!settings.fps) return;
    char value[28];
    std::snprintf(value,sizeof value,"%.1f FPS",fps);
    text(metadata,14,speed_badge.value(last)>0?74:22,cream,value);
}

int Menu::row_step(Page shown) {
    return shown==Page::save || shown==Page::load?72:shown==Page::mapping?32:
        shown==Page::home || shown==Page::display || shown==Page::system?43:47;
}
int Menu::row_height(Page shown) {
    return shown==Page::save || shown==Page::load?65:shown==Page::mapping?30:
        shown==Page::home || shown==Page::display || shown==Page::system?40:42;
}
Menu::Layout Menu::layout() const {
    const float t=std::min(1.f,page_phase+progress(last,page_start,page_duration));
    const float blend=page_blend(t,page_back);
    const float a=page==Page::confirm?blend:1-blend;
    const float scale=settings.motion==0?.96f+.04f*a:1;
    const float x=960-412*slide(),w=362*scale,h=207*scale;
    return {x,blend,(page_back?-80.f:80.f)*(settings.motion==0),x+206-w/2,243-h/2,w,h};
}
Menu::HitBox Menu::footer(unsigned index) const {
    constexpr float offsets[]{26,125,215}, widths[]{94,80,173};
    return {layout().x+offsets[index],500,widths[index],40};
}
void Menu::speed_indicator(bool enabled) { speed_badge.set(enabled,last,duration(enabled?180000:160000)); }
void Menu::draw_speed() const {
    const float t=speed_badge.value(last);
    if (!atlas || t<=0) return;
    const float x=22-(settings.motion==0?12*(1-t):0),y=22;
    draw_card(x,y,86,33,RGBA8(121,28,48,unsigned(205*t)));
    for (unsigned i=0;i<2;++i)
        for (unsigned j=0;j<10;++j)
            vita2d_draw_rectangle(x+11+12*i+j,y+9+j*.7f,1,14-j*1.4f,opacity(cream,t));
    const char digit[]{char('0'+settings.fast_speed),0};
    text(compact,x+42,y+24,opacity(cream,t),digit);
    vita_glyph(0,x+66,y+17,opacity(cream,t));
}
void Menu::cancel_touch() {
    touch_down=credits_drag=slider_drag=false; touch_row=-1; credits_inertia=0;
}
std::uint8_t* Menu::slider_value() {
    if (page==Page::audio) return row==0?&settings.volume:row==2?&settings.music_volume:
        row==4?&settings.effects_volume:row==6?&settings.fast_volume:nullptr;
    if (page==Page::controls && row==2) return &settings.deadzone;
    if (page==Page::display && row==8) return &settings.shader_intensity;
    return nullptr;
}
float Menu::slider_offset(Page shown) { return shown==Page::audio?276:234; }
float Menu::slider_width(Page shown) { return shown==Page::audio?44:80; }
Action Menu::touch(const front::TouchEvent& event) {
    if (event.cancelled) { cancel_touch(); return Action::none; }
    const auto bounds=layout();
    // Controls are actionable once their incoming page has settled.
    if (!open || busy || !settings.touchscreen || position<1 || bounds.blend<1) {
        cancel_touch(); return Action::none;
    }
    const float x=event.point.x-bounds.x,y=event.point.y;
    const bool inside=x>=26 && x<=388;
    int hit=inside && y>=88 && y<88+rows(page)*row_step(page)?
        int((y-88)/row_step(page)):-1;
    if (page==Page::confirm) {
        const float local=event.point.y-bounds.modal_y;
        hit=event.point.x>=bounds.modal_x+13 && event.point.x<=bounds.modal_x+bounds.modal_w-13?
            (local>=89 && local<131?0:local>=137 && local<179?1:-1):-1;
    }
    if (event.pressed) {
        touch_down=true; touch_page=page; touch_row=hit;
        touch_last_y=y; touch_time=last;
        if (page==Page::credits && inside && y>=88 && y<490) {
            credits_drag=true; credits_inertia=scroll_speed=scroll_target=0;
        }
        if (hit>=0) {
            row=unsigned(hit); slot=row;
            confirm_start=last;
        }
    }
    if (!touch_down || touch_page!=page) return Action::none;
    if (credits_drag) {
        if (event.held || event.released) {
            const float delta=touch_last_y-y;
            if (event.held && last>touch_time) {
                credits_inertia=std::clamp(delta*1000000.f/(last-touch_time),-700.f,700.f);
                credits_y=std::clamp(credits_y+delta,0.f,credits_length()-315.f);
            }
            touch_last_y=y; touch_time=last;
        }
        if (event.released) { credits_drag=false; touch_down=false; }
        return Action::none;
    }
    auto* value=slider_value();
    const float slider_left=slider_offset(page);
    if (event.pressed) {
        slider_drag=value && x>=slider_left-14 && hit>=0;
        if (slider_drag) sound=Sound::confirm;
    }
    if (value && slider_drag && touch_row==int(row) && event.held) {
        const float span=slider_width(page);
        const float fraction=std::clamp((x-slider_left)/span,0.f,1.f);
        const unsigned next=page==Page::controls?16+unsigned(std::round(fraction*12))*8:
            unsigned(std::round(fraction*20))*5;
        if (*value!=next || (page==Page::audio && row==0 && settings.mute)) {
            *value=next;
            if (page==Page::audio && row==0) settings.mute=0;
            dirty=true;
            if (event.pressed) sound=Sound::confirm;
        }
    }
    if (!event.released) return Action::none;
    touch_down=false;
    if (!event.tap) return Action::none;
    if (footer(1).contains(event.point)) return input(SCE_CTRL_CIRCLE);
    if (footer(2).contains(event.point) && (page==Page::save || page==Page::load)) return input(SCE_CTRL_SQUARE);
    if (footer(0).contains(event.point) && page!=Page::credits) return input(SCE_CTRL_CROSS);
    if (hit<0 || hit!=touch_row) return Action::none;
    if (slider_drag) { slider_drag=false; return Action::none; }
    return input(SCE_CTRL_CROSS);
}
}
