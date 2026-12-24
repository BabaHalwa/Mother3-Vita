/* SPDX-License-Identifier: GPL-2.0-only */
#include "quick_menu.h"
#include "localization.h"
#include <algorithm>
#include <zlib.h>
#include <cstring>
#include <vector>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <string>

namespace quick {
namespace {
vita2d_texture* create_icon_cache();
vita2d_texture* icon_cache=nullptr;
constexpr auto deep=RGBA8(80,21,32,255), burgundy=RGBA8(121,28,48,255);
constexpr auto berry=RGBA8(173,53,71,255), cream=RGBA8(255,237,204,255);
constexpr auto rose=RGBA8(234,190,176,255), sunflower=RGBA8(232,188,70,255);
constexpr auto shadow=RGBA8(50,14,23,255);
constexpr const char* titles[]{"@quick_menu","@save_state","@load_state","@display","@controls","@audio","@system","@button_mappings","@confirm","@credits","@touchscreen_shortcuts"};
constexpr const char* intervals[]{"@30_seconds","@1_min","@2_min","@3_min","@4_min","@5_min","@10_min"};
constexpr auto& shaders=front::shader_names;
struct CreditLine { const char* text; bool heading=false; };
constexpr char developer_note[]="its december 24th i gotta release this tmrw im genuinely so tired thanks for playing tho!!";
constexpr CreditLine credits[]{
    {"@vita_adaptation",true},{"BabaHalwa"},{"@development_interface_enhancements"},{"@menu_music_and_sound_effects"},
    {"@original_game",true},{"Shigesato Itoi"},{"Nobuhiro Imagawa"},{"Shogo Sakai"},{"Nintendo"},{"HAL Laboratory"},{"Brownie Brown"},{"@original_mother_3_development_team"},
    {"@emulation",true},{"gpSP"},{"Exophase"},{"notaz"},{"davidgfnet"},{"@gpsp_and_libretro_contributors"},
    {"@widescreen_research",true},{"josiahg2502-glitch"},{"@mother3recomp_contributors"},
    {"@english_translation",true},{"Clyde \"Tomato\" Mandelin"},{"JeffMan"},{"Chewy"},{"Lorenzooone"},{"@mother_3_fan_translation_team"},
    {"@spanish_translation",true},{"Jimmytrius / Danionel"},
    {"@french_translation",true},{"Mother VF"},
    {"@german_translation",true},{"Madokami"},
    {"@brazilian_portuguese_translation",true},{"EarthBound Brasil"},
    {"@italian_translation",true},{"snifit"},
    {"@polish_translation",true},{"Voxar"},
    {"@russian_translation",true},{"ThatOneMeganium"},
    {"@hq_audio_patch",true},{"MusicTheorist"},
    {"@supported_translations",true},{"@active_variant"},{"@active_profile"},
    {"@tools_and_libraries",true},{"xerpi / libvita2d"},{"@vitasdk_contributors"},{"@libretro_retroarch_contributors"},{"@vita_audio_playback_reference"},
    {"@special_thanks",true},{"Matthew Stanley (mstan)"},{"@gbarecomp_and_early_experiments"},{"@my_best_friend_deebs"},{"in_fires"},
    {"@startup_music",true},{"Landscapes / Ian Aisling"},{"@music_provided_by_uppbeat"},
    {"@typography",true},{"Fredoka"},{"Pixelify Sans"},{"DejaVu Sans"},{"Brad Conte / SHA-256"}
};
constexpr float credits_length() {
    float height=0;
    for (const auto& line:credits) height+=line.heading?36:26;
    return height-36;
}
constexpr const char* names[]{"@cross","@circle","START","SELECT","@up","@down","@left","@right","L","R","@square","@triangle"};
constexpr const char* actions[]{"GBA A","GBA B","GBA START","GBA SELECT","@move_up","@move_down","@move_left","@move_right","GBA L","GBA R","@display_mode","@screen_scale"};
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
    for(auto choice:language_choices)if(choice>2)return false;
    for (auto key : mapping) {
        if (key>=physical.size()) return false;
    }
    return enhanced<=1 && fullscreen<=1 && linear<=1 && borders<=1 && analog<=1 &&
        deadzone>=16 && deadzone<=112 && shortcuts<=2 && volume<=100 && mute<=1 && fps<=1 && diagnostics<=1 &&
        menu_style<=1 && motion<=2 && startup_intro<=1 && menu_music<=1 && menu_effects<=1 &&
        music_volume<=100 && effects_volume<=100 && shader<front::shader_count && language<=8 && gpu_boost<=2 && gba_color<=1 && shader_intensity<=100 &&
        touchscreen<=1 && touch_shortcuts<=1 && fast_speed>=2 && fast_speed<=5 &&
        fast_audio<=1 && fast_volume<=100 && fast_frameskip<=2 && auto_resume<=2 && auto_interval<7 && touch.valid() && auto_notifications<=1 && confirmation_sound<=1 && confirm_before_loading<=1;
}
bool Settings::repair_touch() {
    bool changed=touch.repair();
    for(auto& choice:language_choices)if(choice>2){choice=0;changed=true;}
    if (shader>=front::shader_count) { shader=0; changed=true; }
    if(language>8){language=0;changed=true;}
    if(confirmation_sound>1){confirmation_sound=0;changed=true;}
    if(confirm_before_loading>1){confirm_before_loading=1;changed=true;}
    if (gpu_boost>2) { gpu_boost=0; changed=true; }
    if (auto_interval>=7) { auto_interval=5; changed=true; }
    if (auto_notifications>1) { auto_notifications=1; changed=true; }
    return changed;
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
    icons=create_icon_cache();
    if(!load_unicode() || !load_notice()){shutdown();return false;}
    return true;
}

bool Menu::load_unicode(){
    auto* f=std::fopen("app0:fonts/unicode.bin","rb");if(!f)return false;
    std::uint32_t h[6]{};
    bool ok=std::fread(h,sizeof h,1,f)==1 && h[0]==0x55334d56 && h[1]==768 && h[2]==768 && h[3]>0 && h[3]<=512 && h[4]==7;
    if(!ok){std::fclose(f);return false;}
    unicode_codes.resize(h[3]);ok=std::fread(unicode_codes.data(),4,h[3],f)==h[3];
    uLong checksum=crc32(0,reinterpret_cast<const Bytef*>(unicode_codes.data()),4*h[3]);
    for(auto& face:unicode_glyphs){face.resize(h[3]);ok=ok && std::fread(face.data(),sizeof(Glyph),h[3],f)==h[3];checksum=crc32(checksum,reinterpret_cast<const Bytef*>(face.data()),sizeof(Glyph)*h[3]);}
    std::vector<unsigned char> compressed(256*1024),pixels(h[1]*h[2]);
    const auto bytes=std::fread(compressed.data(),1,compressed.size(),f);ok=ok && std::feof(f)&&!std::ferror(f);std::fclose(f);
    uLongf length=pixels.size();
    if(!ok || uncompress(pixels.data(),&length,compressed.data(),bytes)!=Z_OK || length!=pixels.size() || crc32(checksum,pixels.data(),pixels.size())!=h[5])return false;
    if(!std::is_sorted(unicode_codes.begin(),unicode_codes.end()) || std::adjacent_find(unicode_codes.begin(),unicode_codes.end())!=unicode_codes.end())return false;
    for(const auto& face:unicode_glyphs)for(const auto& g:face)if(g.x+g.w>h[1]||g.y+g.h>h[2])return false;
    unicode_atlas=vita2d_create_empty_texture(h[1],h[2]);if(!unicode_atlas)return false;
    auto* data=static_cast<unsigned*>(vita2d_texture_get_datap(unicode_atlas));const auto stride=vita2d_texture_get_stride(unicode_atlas)/4;
    for(unsigned y=0;y<h[2];++y)for(unsigned x=0;x<h[1];++x)data[y*stride+x]=RGBA8(255,255,255,pixels[y*h[1]+x]);
    vita2d_texture_set_filters(unicode_atlas,SCE_GXM_TEXTURE_FILTER_LINEAR,SCE_GXM_TEXTURE_FILTER_LINEAR);return true;
}

void Menu::shutdown() {
    if (icon_cache==icons) icon_cache=nullptr;
    for (auto* texture : {atlas,unicode_atlas,notice_atlas,gradient,card,icons}) if (texture) vita2d_free_texture(texture);
    atlas=unicode_atlas=notice_atlas=gradient=card=icons=nullptr;
}

bool Menu::load_notice(){
    auto* f=std::fopen("app0:fonts/notice.bin","rb");if(!f)return false;
    std::uint32_t h[6]{};bool ok=std::fread(h,sizeof h,1,f)==1&&h[0]==0x4e334d56&&h[1]==768&&h[2]==768&&h[3]>0&&h[3]<=512&&h[4]==3;
    if(!ok){std::fclose(f);return false;}
    notice_codes.resize(h[3]);ok=std::fread(notice_codes.data(),4,h[3],f)==h[3];
    auto checksum=crc32(0,reinterpret_cast<const Bytef*>(notice_codes.data()),4*h[3]);
    for(auto& face:notice_glyphs){face.resize(h[3]);ok=ok&&std::fread(face.data(),sizeof(Glyph),h[3],f)==h[3];checksum=crc32(checksum,reinterpret_cast<const Bytef*>(face.data()),sizeof(Glyph)*h[3]);}
    std::vector<unsigned char> packed(256*1024),pixels(h[1]*h[2]);const auto bytes=std::fread(packed.data(),1,packed.size(),f);ok=ok&&std::feof(f)&&!std::ferror(f);std::fclose(f);
    uLongf length=pixels.size();if(!ok||uncompress(pixels.data(),&length,packed.data(),bytes)!=Z_OK||length!=pixels.size()||crc32(checksum,pixels.data(),pixels.size())!=h[5])return false;
    if(!std::is_sorted(notice_codes.begin(),notice_codes.end())||std::adjacent_find(notice_codes.begin(),notice_codes.end())!=notice_codes.end())return false;
    if(!std::binary_search(notice_codes.begin(),notice_codes.end(),unsigned('?')))return false;
    for(const auto& face:notice_glyphs)for(const auto& g:face)if(g.x+g.w>h[1]||g.y+g.h>h[2])return false;
    notice_atlas=vita2d_create_empty_texture(h[1],h[2]);if(!notice_atlas)return false;
    auto* data=static_cast<unsigned*>(vita2d_texture_get_datap(notice_atlas));if(!data){vita2d_free_texture(notice_atlas);notice_atlas=nullptr;return false;}
    auto stride=vita2d_texture_get_stride(notice_atlas)/4;
    for(unsigned y=0;y<h[2];++y)for(unsigned x=0;x<h[1];++x)data[y*stride+x]=RGBA8(255,255,255,pixels[y*h[1]+x]);
    vita2d_texture_set_filters(notice_atlas,SCE_GXM_TEXTURE_FILTER_LINEAR,SCE_GXM_TEXTURE_FILTER_LINEAR);return true;
}
const Menu::Glyph& Menu::notice_glyph(unsigned face,std::uint32_t code) const {
    auto it=std::lower_bound(notice_codes.begin(),notice_codes.end(),code);
    if(it==notice_codes.end()||*it!=code)it=std::lower_bound(notice_codes.begin(),notice_codes.end(),unsigned('?'));
    return notice_glyphs[face][it-notice_codes.begin()];
}
float Menu::notice_measure(unsigned face,const char* value) const {
    float width=0;for(const char* p=l10n::tr(value);*p;)width+=notice_glyph(face,l10n::next(p)).advance/64.f;return width;
}
void Menu::notice_text(unsigned face,float x,float y,unsigned color,const char* value,bool right,float scale) const {
    if(!notice_atlas||!(color>>24))return;
    if(right)x-=notice_measure(face,value)*scale;
    for(const char* p=l10n::tr(value);*p;){const auto& g=notice_glyph(face,l10n::next(p));
        if(g.w&&g.h)vita2d_draw_texture_tint_part_scale(notice_atlas,x+g.left*scale,y+g.top*scale,g.x,g.y,g.w,g.h,scale,scale,color);
        x+=g.advance/64.f*scale;
    }
}

void Menu::draw_startup_error(bool bios_error,unsigned crc,unsigned bytes) const {
    vita2d_draw_rectangle(0,0,960,544,deep);
    text(title,55,80,cream,"Mother 3");
    text(heading,55,135,sunflower,bios_error?"@invalid_bios":"@unsupported_rom");
    char details[192];
    if(bios_error)l10n::format(details,sizeof details,"@bios_requirement");
    else l10n::format(details,sizeof details,"@detected_crc32_08x_size_u",crc,bytes);
    text(label,55,182,cream,details);
    text(small,55,217,rose,bios_error?"ux0:data/mother3/gba_bios.bin":"ux0:data/mother3/mother3.gba");
    text(label,55,261,cream,"@supported_translations");
    for(unsigned i=0;i<8;++i){
        const roms::Variant* v=nullptr;for(const auto& item:roms::variants)if(unsigned(item.language)==i&&!item.hq){v=&item;break;}
        l10n::format(details,sizeof details,"%s v%s",l10n::language_names[i+1],v?v->version:"");
        text(compact,55+(i/4)*440,300+(i%4)*34,rose,details);
    }
    text(label,55,493,sunflower,"@press_cross_or_circle_to_exit");
}

void Menu::toggle() {
    if (!atlas || busy) return;
    if (open && gpu_prompt) { finish_gpu_prompt(false); open=false; return; }
    if (open && page==Page::confirm && mapping_dialog!=MappingDialog::none)
        finish_mapping(false);
    open=!open;
    test_gestures.reset();
    sound=open?Sound::pause:Sound::cancel;
}
Sound Menu::take_sound() {
    const auto event=sound;
    sound=Sound::none;
    return event;
}

void Menu::show_resume() {
    if (!atlas) return;
    resume_prompt=true;
    resume_choice=0;
    sound=Sound::pause;
}
bool Menu::showing_resume() const { return resume_prompt || resume_animation.value(last)>.001f; }
bool Menu::show_language_choice(){
    if(!atlas||!roms::active||!settings.needs_language_choice(unsigned(roms::active->language)))return false;
    language_stage=1;language_row=1;language_animation={};sound=Sound::pause;return true;
}
bool Menu::showing_language_choice() const {return language_stage || language_animation.value(last)>.001f;}
void Menu::draw_language_choice() const {
    const float a=language_animation.value(last),y=12*(1-a);
    vita2d_draw_rectangle(0,0,960,544,opacity(deep,a*.85f));
    draw_card(252,122+y,456,300,opacity(shadow,a));draw_card(248,118+y,456,300,opacity(cream,a));
    text(heading,273,162+y,opacity(deep,a),"@language");
    if(language_stage!=1){
        text(label,273,211+y,opacity(deep,a),"@language_change_anytime",false,402);
        text(compact,273,249+y,opacity(burgundy,a),"@language_change_path",false,402);
        text(small,273,389+y,opacity(burgundy,a),"@continue");return;
    }
    char detected[160];l10n::format(detected,sizeof detected,"%s v%s",l10n::language_names[unsigned(roms::active->language)+1],roms::active->version);
    text(label,273,211+y,opacity(burgundy,a),detected,false,402);
    draw_card(269,248+y+language_row*58,414,48,opacity(burgundy,a));
    text(label,289,281+y,opacity(language_row?deep:cream,a),"English");
    text(label,289,339+y,opacity(language_row?cream:deep,a),l10n::language_names[unsigned(roms::active->language)+1]);
}
bool Menu::show_hq_warning() {
    if(!atlas || !roms::active || !roms::active->hq || hq_seen || showing_language_choice())return false;
    hq_seen=hq_prompt=true;hq_armed=false;hq_row=hq_previous=0;hq_animation={};sound=Sound::pause;
    return true;
}
bool Menu::showing_hq_warning() const {return hq_prompt || hq_animation.value(last)>.001f;}
Action Menu::hq_warning_input(unsigned raw,const front::TouchEvent& event) {
    if(!hq_prompt)return Action::none;
    if(!hq_armed){
        hq_previous=raw;
        // Require a neutral sample after both startup buttons and fingers lift.
        if(!raw && !event.contacts && !event.released)hq_armed=true;
        return Action::none;
    }
    const auto pressed=raw&~hq_previous;hq_previous=raw;
    const auto action=input(pressed);
    return action==Action::none?touch(event):action;
}
float Menu::warning_paragraph(float y,const char* key,unsigned color,unsigned face,bool draw,float x,float width,float scale,bool credits) const {
    std::string line;const char* p=l10n::tr(key);
    const auto flush=[&]{
        if(draw && (!credits || (y>=100&&y<=485))){
            const auto ink=credits?opacity(color,(color>>24)/255.f*std::min({1.f,(y-100)/12,(485-y)/19})):color;
            notice_text(face,x,y,ink,line.c_str(),false,scale);
        }
        y+=25*scale;
    };
    while(*p){
        while(*p==' ')++p;
        const char* end=p;while(*end && *end!=' ')++end;
        const std::string word(p,end);
        const auto next=line.empty()?word:line+" "+word;
        if(!line.empty() && notice_measure(face,next.c_str())*scale>width){
            flush();line=word;
        }else line=next;
        p=end;
    }
    if(!line.empty())flush();
    return y+12*scale;
}
float Menu::credit_note_height() const {return warning_paragraph(0,developer_note,0,0,false,0,346,.8f);}
float Menu::hq_warning_buttons() const {
    float y=0;for(const char* key:{"@hq_audio_performance","@hq_audio_mixer","@hq_audio_recommendation","@hq_audio_apology"})
        y=warning_paragraph(y,key,0,!std::strcmp(key,"@hq_audio_recommendation")?1:0,false);
    return 100+y+32;
}
void Menu::draw_hq_warning() const {
    const float a=hq_animation.value(last),dy=12*(1-a);
    const float buttons=hq_warning_buttons(),bottom=buttons+102;
    vita2d_draw_rectangle(0,0,960,544,deep);
    draw_card(60,20+dy,848,bottom,opacity(shadow,a));draw_card(56,16+dy,848,bottom,opacity(cream,a));
    text(heading,88,65+dy,opacity(deep,a),"@hq_audio_detected",false,784);
    float y=warning_paragraph(100+dy,"@hq_audio_performance",opacity(deep,a));
    y=warning_paragraph(y,"@hq_audio_mixer",opacity(deep,a));
    y=warning_paragraph(y,"@hq_audio_recommendation",opacity(burgundy,a),1);
    y=warning_paragraph(y,"@hq_audio_apology",opacity(burgundy,a));
    notice_text(2,872,y+3,opacity(burgundy,a),"-Halwa",true);
    vita2d_draw_rectangle(80,buttons-12+dy,800,1,opacity(rose,a));
    if(hq_row==0)draw_card(80,buttons+dy,800,44,opacity(burgundy,a));
    text(compact,100,buttons+29+dy,opacity(hq_row==0?cream:deep,a),"@exit_game",false,400);
    text(small,860,buttons+28+dy,opacity(hq_row==0?cream:burgundy,a),"@recommended",true,300);
    if(hq_row==1)draw_card(80,buttons+50+dy,800,40,opacity(burgundy,a*.14f));
    notice_text(0,480-notice_measure(0,"@continue_anyway")/2,buttons+78+dy,opacity(burgundy,a),"@continue_anyway");
}
void Menu::draw_resume() const {
    const float a=resume_animation.value(last),y=12*(1-a);
    vita2d_draw_rectangle(0,0,960,544,opacity(deep,a*.75f));
    draw_card(269,115+y,430,332,opacity(shadow,a));
    draw_card(265,110+y,430,332,opacity(cream,a));
    text(compact,285,145+y,opacity(deep,a),"@continue_where_you_left_off");
    if (resume_slot.thumbnail)
        vita2d_draw_texture_tint_scale(resume_slot.thumbnail,390,169+y,3,3,opacity(0xffffffffu,a));
    char stamp[48]="@checkpoint_time_unavailable";
    const auto when=static_cast<std::time_t>(resume_slot.time);
    if (const auto* tm=std::localtime(&when)) std::strftime(stamp,sizeof stamp,"%Y-%m-%d  %H:%M",tm);
    text(metadata,363,314+y,opacity(burgundy,a),stamp);
    draw_card(285,326+y+resume_choice*48,390,42,opacity(burgundy,a));
    text(label,305,355+y,opacity(resume_choice?deep:cream,a),"@continue");
    text(label,305,403+y,opacity(resume_choice?cream:deep,a),"@start_normally");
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
    validate_editor();
    const unsigned time=duration(open?240000:200000);
    const float dt=last && time ? std::min(1.f,float(now-last)/time) : 0;
    const float seconds=last?std::min(.1f,float(now-last)/1000000):0;
    position=time?std::clamp(position+(open?dt:-dt),0.f,1.f):float(open);
    last=now;
    save_notice.tick(last,settings.auto_resume && settings.auto_notifications);
    resume_animation.set(resume_prompt?1.f:0.f,last,duration(180000));
    if(language_stage==2 && now>=language_message_end)language_stage=0;
    language_animation.set(language_stage?1.f:0.f,last,duration(180000));
    hq_animation.set(hq_prompt?1.f:0.f,last,duration(180000));
    editor_animation.set(page==Page::touch?1.f:0.f,last,duration(180000));
    style.set(settings.menu_style==0,last,duration(180000));
    selection.set(float(row),last,duration(90000));
    lift.set(float(row),last,duration(120000));
    const bool enabled=page==Page::load && row==5 ? settings.confirm_before_loading :
        page==Page::display && row==3 ? settings.borders :
        page==Page::display && row==7 ? settings.gba_color :
        page==Page::audio && row==1 ? settings.menu_music :
        page==Page::audio && row==3 ? settings.menu_effects :
        page==Page::controls && row==1 ? settings.analog :
        page==Page::controls && row==5 ? settings.touchscreen :
        page==Page::controls && row==6 ? settings.touch_shortcuts :
        page==Page::system && row==2 ? settings.fps :
        page==Page::system && row==3 ? settings.diagnostics :
        page==Page::system && row==10 ? settings.auto_notifications : page==Page::system && row==4 && settings.startup_intro;
    const bool same_switch=switch_page==page && switch_row==row;
    switch_fill.set(enabled,last,same_switch?duration(140000):0);
    const float level=page==Page::system?settings.auto_interval/6.f:page==Page::display?settings.shader_intensity/100.f:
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
            credits_y=std::clamp(credits_y+seconds*(inertial?credits_inertia:scroll_speed),0.f,credits_length()+credit_note_height()-315.f);
            credits_inertia*=std::exp(-seconds*6);
        }
    }
    if (status!=current_status) {
        current_status=status;
        toast_start=last;
    }
    if (settings.motion==2) page_duration=0;
    if(page!=Page::confirm && progress(last,page_start,page_duration)>=1)gpu_prompt_style=false;
}

void Menu::go(Page next, bool back) {
    if(next==Page::confirm)gpu_prompt_style=false;
    validate_editor();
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
    if (next==Page::touch) {
        editor_zone=0; editor_gesture=1; editor_section=0; editor_testing=false;
        old_layout=settings.touch.layout; layout_animation.from=layout_animation.to=1;
        editor_action=unsigned(settings.touch.bindings[settings.touch.layout][0].dual);
        icon_selection.set(editor_action%7,last,0);
        icon_row.set(editor_action/7,last,0);
        test_gestures.reset();
    }
    if (next==Page::credits) credits_y=scroll_speed=scroll_target=0;
    row=next==Page::confirm?1:return_row;
    selection.set(row,last,0);
    lift.set(row,last,0);
    status=nullptr;
}

unsigned Menu::rows(Page shown) {
    switch(shown) {
    case Page::home: return 9;
    case Page::save: return 5;
    case Page::load: return 6;
    case Page::controls: return 7;
    case Page::audio: return 8;
    case Page::system: return 12;
    case Page::touch: return 0;
    case Page::display: return 10;
    case Page::confirm: return 2;
    case Page::mapping: return 12;
    case Page::credits: return 0;
    }
    return 0;
}

unsigned Menu::shared_actions(unsigned action) const {
    unsigned mask=0;
    for (unsigned i=0;i<settings.mapping.size();++i)
        if (i!=action && settings.mapping[i]==settings.mapping[action]) mask|=1u<<i;
    return mask;
}

void Menu::finish_mapping(bool assign) {
    if (assign) {
        settings.mapping[confirmation_row]=pending_button;
        dirty=true;
    }
    sound=assign?Sound::confirm:Sound::cancel;
    go(previous,true);
    row=confirmation_row;
    selection.set(row,last,0);
    lift.set(row,last,0);
}

bool Menu::capture_buttons(unsigned raw) {
    if (!open || busy || page!=Page::confirm || mapping_dialog!=MappingDialog::capture) return false;
    if (!capture_armed) {
        if (!raw) capture_armed=true;
        return true;
    }
    if (!raw) return true;
    // Reject simultaneous buttons and require another full release before retry.
    capture_armed=false;
    if (raw&(raw-1)) return true;
    const auto found=std::find(physical.begin(),physical.end(),raw);
    if (found==physical.end()) return true;
    pending_button=unsigned(found-physical.begin());
    bool conflict=false;
    for (unsigned i=0;i<settings.mapping.size();++i)
        conflict|=i!=confirmation_row && settings.mapping[i]==pending_button;
    if (conflict) {
        mapping_dialog=MappingDialog::conflict;
        row=1;
        selection.set(row,last,0);
        sound=Sound::confirm;
    } else finish_mapping(true);
    return true;
}

Action Menu::input(unsigned pressed) {
    if(showing_language_choice()){
        if(language_stage==1){
            if(pressed&(SCE_CTRL_UP|SCE_CTRL_DOWN|SCE_CTRL_LEFT|SCE_CTRL_RIGHT)){language_row^=1;sound=Sound::navigate;}
            if(pressed&SCE_CTRL_CROSS){
                const unsigned detected=unsigned(roms::active->language);
                settings.language_choices[detected]=language_row?2:1;settings.language=0;dirty=true;
                l10n::select(settings.interface_language(detected),roms::active->language);
                language_stage=2;language_message_end=last+2800000;sound=Sound::confirm;
            }
        }else if(language_stage==2 && (pressed&SCE_CTRL_CROSS) && last+2000000<=language_message_end) {
            // Keep the explanation visible for at least 800 ms.
        }else if(language_stage==2 && (pressed&SCE_CTRL_CROSS))language_stage=0;
        return Action::none;
    }
    if(showing_hq_warning()){
        if(!hq_prompt || !hq_armed)return Action::none;
        if(pressed&(SCE_CTRL_UP|SCE_CTRL_DOWN|SCE_CTRL_LEFT|SCE_CTRL_RIGHT)){hq_row^=1;sound=Sound::navigate;}
        if(pressed&(SCE_CTRL_CROSS|SCE_CTRL_CIRCLE)){
            const bool exit=hq_row==0 || (pressed&SCE_CTRL_CIRCLE);
            hq_prompt=false;sound=(pressed&SCE_CTRL_CIRCLE)?Sound::cancel:Sound::confirm;
            return exit?Action::exit:Action::resume;
        }
        return Action::none;
    }
    validate_editor();
    if (resume_prompt) {
        if (pressed&(SCE_CTRL_UP|SCE_CTRL_DOWN)) {
            resume_choice^=1;
            sound=Sound::navigate;
        }
        if (pressed&(SCE_CTRL_CROSS|SCE_CTRL_CIRCLE)) {
            const bool normal=resume_choice || (pressed&SCE_CTRL_CIRCLE);
            resume_prompt=false;
            sound=normal?Sound::cancel:Sound::confirm;
            return normal?Action::start_normally:Action::resume;
        }
        return Action::none;
    }
    if (busy || !open || !pressed) return Action::none;
    if (page==Page::touch) { editor_input(pressed); return Action::none; }
    // Capture consumes physical presses separately, including Circle. Touch Back
    // remains a cancellation route without reserving a mappable physical button.
    if (page==Page::confirm && mapping_dialog==MappingDialog::capture) {
        if (pressed&SCE_CTRL_CIRCLE) finish_mapping(false);
        return Action::none;
    }
    const auto old_page=page;
    const auto old_row=row;
    const auto old_settings=settings;
    const bool was_gpu_prompt=gpu_prompt;
    const auto action=handle_input(pressed);
    if(was_gpu_prompt&&!gpu_prompt)return action;
    if (old_page==Page::confirm && page!=old_page && mapping_dialog!=MappingDialog::none)
        return action; // finish_mapping already selected the appropriate sound.
    const bool cancel=pressed&SCE_CTRL_CIRCLE ||
        (old_page==Page::confirm && page!=old_page && action==Action::none);
    if (cancel) sound=Sound::cancel;
    else if ((pressed&SCE_CTRL_CROSS) || action!=Action::none || page!=old_page ||
             old_settings.confirmation_sound!=settings.confirmation_sound) sound=Sound::confirm;
    else if (row!=old_row || std::memcmp(&old_settings,&settings,sizeof settings)) sound=Sound::navigate;
    return action;
}

Action Menu::handle_input(unsigned pressed) {
    if (gpu_prompt && page==Page::confirm && (pressed&(SCE_CTRL_CIRCLE|SCE_CTRL_CROSS))) {
        finish_gpu_prompt(!(pressed&SCE_CTRL_CIRCLE)&&row==0);
        return Action::none;
    }
    if (pressed&SCE_CTRL_CIRCLE) {
        if (page==Page::home) toggle();
        else if (page==Page::confirm) {
            if (mapping_dialog!=MappingDialog::none) finish_mapping(false);
            else { go(previous,true); row=confirmation_row; selection.set(row,last,0); }
        }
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
        mapping_dialog=MappingDialog::none;
        previous=page;
        confirmation_row=row;
        confirmation=action;
        go(Page::confirm);
    };
    if (page==Page::confirm && select) {
        if (mapping_dialog==MappingDialog::conflict) {
            finish_mapping(row==0);
            return Action::none;
        }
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
        if(page==Page::load && row==5){
            if(pressed&(SCE_CTRL_CROSS|SCE_CTRL_LEFT|SCE_CTRL_RIGHT)){settings.confirm_before_loading^=1;dirty=true;}
            return Action::none;
        }
        slot=row;
        if ((pressed&SCE_CTRL_SQUARE) && slots[slot].occupied) confirm(Action::erase);
        else if (select && page==Page::save) {
            if (!slots[slot].occupied) return Action::save;
            confirm(Action::save);
        } else if (select && slots[slot].occupied) {
            if(settings.confirm_before_loading)confirm(Action::load);
            else return Action::load;
        }
        return Action::none;
    }
    if (!(pressed&(SCE_CTRL_LEFT|SCE_CTRL_RIGHT|SCE_CTRL_CROSS))) return Action::none;
    switch(page) {
    case Page::display: {
        std::uint8_t* values[]{&settings.enhanced,&settings.fullscreen,&settings.linear,&settings.borders};
        if (row<4) *values[row]^=1;
        else if (row==4) settings.menu_style^=1;
        else if (row==5) settings.motion=(settings.motion+3+direction)%3;
        else if (row==6) settings.shader=front::cycle_shader(settings.shader,direction);
        else if (row==7) settings.gba_color^=1;
        else if (row==8) settings.shader_intensity=std::clamp(int(settings.shader_intensity)+5*direction,0,100);
        else settings.gpu_boost=(settings.gpu_boost+3+direction)%3;
        break;
    }
    case Page::controls:
        if (row==0) { if (select) go(Page::mapping); return Action::none; }
        if (row==1) settings.analog^=1;
        if (row==2) settings.deadzone=std::clamp(int(settings.deadzone)+direction*8,16,112);
        if (row==3) settings.shortcuts=(settings.shortcuts+3+direction)%3;
        if (row==4 && select) { Settings defaults; settings.mapping=defaults.mapping; settings.analog=1; settings.deadzone=64; settings.shortcuts=0; settings.touch=defaults.touch; settings.touch_shortcuts=1; }
        if (row==5) settings.touchscreen^=1;
        if (row==6) { if (select) go(Page::touch); return Action::none; }
        break;
    case Page::mapping: {
        if (select) {
            previous=page;
            confirmation_row=row;
            mapping_dialog=MappingDialog::capture;
            capture_armed=false;
            go(Page::confirm);
        }
        return Action::none;
    }
    case Page::audio: {
        if (row==1) settings.menu_music^=1;
        else if (row==3) settings.menu_effects^=1;
        else if (row==5) settings.fast_audio^=1;
        else if (row==7) settings.confirmation_sound^=1;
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
        if (row==8) settings.auto_resume=(settings.auto_resume+3+direction)%3;
        if (row==9) {
            if (!settings.auto_resume) return Action::none;
            settings.auto_interval=std::clamp(int(settings.auto_interval)+direction,0,6);
        }
        if(row==11)settings.language=(settings.language+9+direction)%9;
        if (row==10) {
            if (!settings.auto_resume) return Action::none;
            settings.auto_notifications^=1;
        }
        break;
    default: return Action::none;
    }
    dirty=true;
    return Action::none;
}


const Menu::Glyph& Menu::glyph(Face face,std::uint32_t code) const {
    if(code>=32&&code<=126)return glyphs[face][code-32];
    auto it=std::lower_bound(unicode_codes.begin(),unicode_codes.end(),code);
    if(it!=unicode_codes.end()&&*it==code)return unicode_glyphs[face][it-unicode_codes.begin()];
    it=std::lower_bound(unicode_codes.begin(),unicode_codes.end(),0xfffdu);
    return it!=unicode_codes.end()&&*it==0xfffd?unicode_glyphs[face][it-unicode_codes.begin()]:glyphs[face]['?'-32];
}
float Menu::measure(Face face,const char* value) const {
    float width=0;for(const char* p=l10n::tr(value);*p;)width+=glyph(face,l10n::next(p)).advance/64.f;return width;
}
void Menu::text(Face face,float x,float y,unsigned color,const char* value,bool right,float max_width) const {
    if (!atlas || !(color>>24)) return;
    value=l10n::tr(value);const float width=measure(face,value);
    // Preserve all English glyph coordinates; fit longer translations within existing panels.
    const float limit=max_width>0?max_width:right?170.f:face==title?650.f:face==heading?320.f:face==metadata?310.f:280.f;
    const float scale=l10n::current()&&width>limit?limit/width:1.f;
    if(right)x-=width*scale;
    for(const char* p=value;*p;){
        const auto code=l10n::next(p);const auto& g=glyph(face,code);
        auto* source=code>=32&&code<=126?atlas:unicode_atlas;
        if(g.w&&g.h){
            if(scale==1)vita2d_draw_texture_tint_part(source,std::round(x+g.left),std::round(y+g.top),g.x,g.y,g.w,g.h,color);
            else vita2d_draw_texture_tint_part_scale(source,x+g.left*scale,y+g.top*scale,g.x,g.y,g.w,g.h,scale,scale,color);
        }
        x+=g.advance/64.f*scale;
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
    if (editor_blend()>.5f) return;
    text(title,27,64,opacity(cream,a),"Mother 3");
    text(small,30,95,opacity(rose,a),"@take_a_little_break");
    vita2d_draw_rectangle(30,443,3,11,opacity(sunflower,a));
    vita2d_draw_rectangle(36,443,3,11,opacity(sunflower,a));
    text(metadata,47,456,opacity(sunflower,a),"@paused");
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

namespace {
struct IconRaster {
    unsigned* pixels;
    unsigned stride,ox=0,oy=0;
    void paint(float x0,float y0,float x1,float y1,float radius,bool disk) {
        const float dx=x1-x0,dy=y1-y0,denom=dx*dx+dy*dy;
        const int left=std::max(0,int(std::floor(std::min(x0,x1)-radius-1)));
        const int right=std::min(39,int(std::ceil(std::max(x0,x1)+radius+1)));
        const int top=std::max(0,int(std::floor(std::min(y0,y1)-radius-1)));
        const int bottom=std::min(39,int(std::ceil(std::max(y0,y1)+radius+1)));
        for (int y=top;y<=bottom;++y) for (int x=left;x<=right;++x) {
            const float t=disk || denom==0?0:std::clamp(((x-x0)*dx+(y-y0)*dy)/denom,0.f,1.f);
            const float distance=std::hypot(x-x0-t*dx,y-y0-t*dy);
            const unsigned alpha=unsigned(255*std::clamp(radius+.5f-distance,0.f,1.f));
            auto& pixel=pixels[(oy+y)*stride+ox+x];
            pixel=0xffffffu|(std::max(alpha,pixel>>24)<<24);
        }
    }
};
IconRaster* icon_raster=nullptr;
void icon_line(float x,float y,float xx,float yy,unsigned color) {
    if (icon_raster) icon_raster->paint(x,y,xx,yy,.5f,false);
    else vita2d_draw_line(x,y,xx,yy,color);
}
void icon_dot(float x,float y,float radius,unsigned color) {
    if (icon_raster) icon_raster->paint(x,y,x,y,radius,true);
    else vita2d_draw_fill_circle(x,y,radius,color);
}
void cached_icon(unsigned id,float x,float y,float scale,unsigned color) {
    vita2d_draw_texture_tint_part_scale(icon_cache,x-20*scale,y-20*scale,
        (id%8)*40,(id/8)*40,40,40,scale,scale,color);
}
void touch_ring(float x,float y,float radius,unsigned color) {
    for (unsigned i=0;i<16;++i) {
        const float a=i*6.2831853f/16,b=(i+1)*6.2831853f/16;
        icon_line(x+std::cos(a)*radius,y+std::sin(a)*radius,
                           x+std::cos(b)*radius,y+std::sin(b)*radius,color);
    }
}
void shortcut_icon(front::Shortcut action,float x,float y,float size,unsigned color) {
    if (icon_cache && !icon_raster && action<front::Shortcut::count) { cached_icon(unsigned(action),x,y,size,color); return; }
    const auto line=[&](float a,float b,float c,float d) {
        icon_line(x+a*size,y+b*size,x+c*size,y+d*size,color);
    };
    const auto box=[&](float a,float b,float w,float h) {
        line(a,b,a+w,b); line(a+w,b,a+w,b+h); line(a+w,b+h,a,b+h); line(a,b+h,a,b);
    };
    using A=front::Shortcut;
    switch(action) {
    case A::none: touch_ring(x,y,7*size,color); line(-5,5,5,-5); break;
    case A::menu: for(int i=-1;i<=1;++i) line(-8,i*5,8,i*5); break;
    case A::fast_forward: case A::fast_speed:
        for(int i=0;i<2;++i) { float a=-8+i*9; line(a,-7,a+8,0); line(a+8,0,a,7); line(a,7,a,-7); }
        if(action==A::fast_speed) { line(-7,11,7,11); line(0,8,0,14); } break;
    case A::widescreen: box(-10,-6,20,12); line(-15,0,-10,0); line(10,0,15,0); break;
    case A::scale: box(-7,-5,14,10); line(-12,-4,-12,-10); line(-12,-10,-6,-10);
        line(12,4,12,10); line(12,10,6,10); break;
    case A::shader:
        for(int i=-1;i<=1;++i) for(int j=-1;j<=1;++j) {
            icon_dot(x+i*6*size,y+j*6*size,1.5f*size,color);
        }
        break;
    case A::color: touch_ring(x-4*size,y+3*size,5*size,color); touch_ring(x+4*size,y+3*size,5*size,color);
        touch_ring(x,y-4*size,5*size,color); break;
    case A::audio: box(-9,-3,4,6); line(-5,-3,2,-8); line(2,-8,2,8); line(2,8,-5,3);
        line(6,-6,10,0); line(10,0,6,6); break;
    case A::save_menu: case A::load_menu: case A::quick_save: case A::quick_load:
        box(-9,-9,18,18); box(-4,-9,8,5); box(-5,3,10,6);
        if(action==A::quick_save || action==A::quick_load) { line(13,-6,13,6); line(10,0,16,0); }
        else { line(-13,-6,-13,6); line(-16,0,-10,0); }
        if(action==A::load_menu || action==A::quick_load) { line(-3,0,0,-3); line(0,-3,3,0); }
        break;
    case A::fps: box(-11,-7,22,14); line(-7,3,-4,-2); line(-4,-2,0,3); line(0,3,7,-4); break;
    default: break;
    }
}
void gesture_icon(float x,float y,bool dual,float radius,unsigned color) {
    if (icon_cache && !icon_raster && radius==5) { cached_icon(14+unsigned(dual),x,y,1,color); return; }
    touch_ring(x,y,radius,color);
    icon_dot(x,y,2,color);
    if (dual) touch_ring(x+7,y-5,radius,color);
}
vita2d_texture* create_icon_cache() {
    auto* texture=vita2d_create_empty_texture(320,80);
    if (!texture) return nullptr;
    auto* data=static_cast<unsigned*>(vita2d_texture_get_datap(texture));
    const unsigned bytes=vita2d_texture_get_stride(texture);
    if (!data || bytes<320*4) { vita2d_free_texture(texture); return nullptr; }
    std::memset(data,0,bytes*80);
    IconRaster raster{data,bytes/4};
    icon_raster=&raster;
    for (unsigned i=0;i<16;++i) {
        raster.ox=(i%8)*40; raster.oy=(i/8)*40;
        if (i<14) shortcut_icon(front::Shortcut(i),20,20,1,0xffffffffu);
        else gesture_icon(20,20,i==15,5,0xffffffffu);
    }
    icon_raster=nullptr;
    vita2d_texture_set_filters(texture,SCE_GXM_TEXTURE_FILTER_LINEAR,SCE_GXM_TEXTURE_FILTER_LINEAR);
    icon_cache=texture;
    return texture;
}
}

void Menu::open_page(Page next) { if (!atlas) return; open=true; go(next); sound=Sound::pause; }
bool Menu::ask_gpu_boost(int current,int recommended) {
    if (!atlas || busy || showing_resume() || page==Page::confirm) return false;
    gpu_current=current;gpu_recommended=recommended;gpu_answer=0;
    gpu_return_to_game=!open;open=true;
    previous=page;confirmation_row=row;mapping_dialog=MappingDialog::none;
    go(Page::confirm);gpu_prompt=gpu_prompt_style=true;sound=Sound::pause;
    return true;
}
void Menu::finish_gpu_prompt(bool accepted) {
    gpu_answer=accepted?1:-1;gpu_prompt=false;
    go(previous,true);row=confirmation_row;selection.set(row,last,0);
    if(gpu_return_to_game)open=false;
    sound=accepted?Sound::confirm:Sound::cancel;
}
int Menu::take_gpu_decision(){const int answer=gpu_answer;gpu_answer=0;return answer;}
void Menu::cancel_gpu_prompt(){if(gpu_prompt)finish_gpu_prompt(false);}

void Menu::confirm_quick_load() {
    if (!atlas) return;
    open=true; previous=Page::home; confirmation_row=0;
    mapping_dialog=MappingDialog::none; confirmation=Action::quick_load;
    go(Page::confirm); sound=Sound::pause;
}
void Menu::manual_load_completed() {
    open=true;cancel_touch();go(Page::home,true);
    row=0;selection.set(0,last,0);lift.set(0,last,0);
}
void Menu::notify(const char* message) {
    l10n::format(feedback.data(),feedback.size(),"%s",message);
    feedback_time=last;
}
void Menu::draw_feedback() const {
    if (!atlas || !feedback[0] || last-feedback_time>2200000 || (open && !editor_testing)) return;
    const float alpha=settings.motion==2?1.f:last<feedback_time+1800000?progress(last,feedback_time,duration(160000)):
        1-progress(last,feedback_time+1800000,400000);
    const float y=490+(settings.motion==0?10*(1-ease(alpha)):0);
    draw_card(309,y,342,36,opacity(deep,alpha*.94f));
    text(small,325,y+25,opacity(cream,alpha),feedback.data());
}
void Menu::auto_save_started() { save_notice.start(last,settings.auto_resume && settings.auto_notifications); }
void Menu::auto_save_finished(bool success) { save_notice.finish(last,success,settings.auto_resume && settings.auto_notifications); }
void Menu::draw_auto_save() const {
    if (!atlas || !settings.auto_resume || !settings.auto_notifications) return;
    const float a=save_notice.alpha(last,settings.motion);
    if (a<=0) return;
    using Stage=front::AutoSaveNotice::Stage;
    const auto stage=save_notice.stage;
    const float width=stage==Stage::failed?216:184;
    const float x=944-width+(settings.motion==2?0:(settings.motion==1?12:24)*(1-ease(save_notice.entry(last,settings.motion))));
    constexpr float y=492;
    draw_card(x+2,y+2,width,36,opacity(shadow,a*.7f));
    draw_card(x,y,width,36,opacity(deep,a*.94f));
    if (stage==Stage::saving) {
        const float bob=settings.motion==2?0:std::sin((last-save_notice.entered)/140000.f)*(settings.motion==1?.5f:1.5f);
        shortcut_icon(front::Shortcut::quick_save,x+21,y+16+bob,.72f,opacity(sunflower,a));
        const unsigned dots=settings.motion==2?3:1+unsigned((last-save_notice.entered)/180000)%3;
        for (unsigned i=0;i<dots;++i) vita2d_draw_rectangle(x+14+i*5,y+29,3,2,opacity(sunflower,a));
    } else if (stage==Stage::saved) {
        vita2d_draw_line(x+12,y+18,x+19,y+25,opacity(sunflower,a));
        vita2d_draw_line(x+19,y+25,x+30,y+11,opacity(sunflower,a));
        vita2d_draw_line(x+12,y+19,x+19,y+26,opacity(sunflower,a));
    } else {
        shortcut_icon(front::Shortcut::none,x+21,y+18,.85f,opacity(rose,a));
    }
    text(small,x+43,y+25,opacity(cream,a),stage==Stage::saving?"@saving":stage==Stage::saved?"@auto_saved":"@auto_save_failed",false,width-54);
}
float Menu::editor_blend() const { return editor_animation.value(last)*slide(); }
bool Menu::editor_transitioning() const {
    const auto blend=editor_blend();
    return blend>.001f && (blend<.999f || layout_animation.value(last)<.999f);
}
void Menu::validate_editor() {
    dirty|=settings.repair_touch();
    const unsigned count=front::zone_count(settings.touch.layout);
    if (editor_zone>=count) editor_zone=0;
    if (editor_gesture>1) editor_gesture=1;
    if (editor_action>=unsigned(front::Shortcut::count)) editor_action=0;
    if (editor_section>=6) editor_section=0;
    if (old_layout>=5) { old_layout=settings.touch.layout; layout_animation={1,1,last,0}; }
    const auto repair_tween=[&](Tween& tween,float limit,float fallback) {
        if (!std::isfinite(tween.from) || !std::isfinite(tween.to) || tween.from<0 || tween.to<0 ||
            tween.from>limit || tween.to>limit || tween.duration>1000000 || tween.start>last)
            tween={fallback,fallback,last,0};
    };
    repair_tween(layout_animation,1,1);
    repair_tween(editor_animation,1,page==Page::touch?1:0);
    repair_tween(icon_selection,6,editor_action%7);
    repair_tween(icon_row,1,editor_action/7);
    if (!std::isfinite(page_phase) || page_phase<0 || page_phase>1) page_phase=0;
    if (page_start>last) page_start=last;
    if (page_duration>1000000) page_duration=duration(180000);
}
void Menu::editor_layout(unsigned next) {
    if (next>=5) return;
    if (next==settings.touch.layout) return;
    old_layout=settings.touch.layout; settings.touch.layout=next;
    layout_animation={0,1,last,duration(220000)};
    editor_zone=0; test_gestures.reset(); dirty=true; sound=Sound::confirm;
    editor_action=unsigned(settings.touch.bindings[next][0].dual);
}
void Menu::editor_select() {
    auto& binding=settings.touch.bindings[settings.touch.layout][editor_zone];
    const auto old=editor_gesture?binding.dual:binding.single;
    if (editor_gesture) binding.dual=front::Shortcut(editor_action);
    else binding.single=front::Shortcut(editor_action);
    if (old!=front::Shortcut(editor_action)) {
        changed_layout=settings.touch.layout; changed_zone=editor_zone; changed_gesture=editor_gesture;
        assignment_changed=last;
    }
    dirty=true; sound=Sound::confirm;
}
void Menu::editor_input(unsigned pressed) {
    if (pressed&SCE_CTRL_CIRCLE) {
        if (editor_testing) { editor_testing=false; test_gestures.reset(); }
        else go(Page::controls,true);
        sound=Sound::cancel; return;
    }
    if (pressed&SCE_CTRL_SQUARE) { editor_testing=!editor_testing; test_gestures.reset(); sound=Sound::confirm; return; }
    if (editor_testing) return;
    if (pressed&SCE_CTRL_LTRIGGER) editor_section=(editor_section+5)%6;
    if (pressed&SCE_CTRL_RTRIGGER) editor_section=(editor_section+1)%6;
    if (pressed&SCE_CTRL_TRIANGLE) { editor_gesture^=1; gesture_demo=last; sound=Sound::navigate; }
    int delta=(pressed&(SCE_CTRL_LEFT|SCE_CTRL_UP))?-1:(pressed&(SCE_CTRL_RIGHT|SCE_CTRL_DOWN))?1:0;
    if (editor_section==0 && delta) editor_zone=(editor_zone+front::zone_count(settings.touch.layout)+delta)%front::zone_count(settings.touch.layout);
    if (editor_section==1 && delta) editor_layout((settings.touch.layout+5+delta)%5);
    if (editor_section==2 && delta) { editor_gesture^=1; gesture_demo=last; }
    if (editor_section==3 && delta) {
        const int step=pressed&(SCE_CTRL_UP|SCE_CTRL_DOWN)?7:1;
        editor_action=(editor_action+14+delta*step)%14;
    }
    if (editor_section<3) {
        const auto b=settings.touch.bindings[settings.touch.layout][editor_zone];
        editor_action=unsigned(editor_gesture?b.dual:b.single);
    }
    if (pressed&SCE_CTRL_CROSS) {
        if (editor_section==3) editor_select();
        else if (editor_section==4) { editor_testing=true; test_gestures.reset(); }
        else if (editor_section==5) { settings.touch_shortcuts^=1; dirty=true; }
        else editor_section++;
        sound=Sound::confirm;
    } else if (pressed) sound=Sound::navigate;
    icon_selection.set(editor_action%7,last,duration(90000));
    icon_row.set(editor_action/7,last,duration(90000));
}
void Menu::editor_touch(const front::TouchEvent& event) {
    if ((!settings.touchscreen && !editor_testing) || position<1 || editor_blend()<.99f) return;
    if (event.released && event.tap && HitBox{800,264,124,69}.contains(event.point)) {
        editor_testing=!editor_testing; test_gestures.reset(); sound=Sound::confirm; return;
    }
    if (editor_testing) {
        auto p=event.point;
        const bool inside=HitBox{24,96,600,340}.contains(p);
        p={(p.x-24)*960/600,(p.y-96)*544/340};
        const auto hit=test_gestures.update(settings.touch,event.contacts && !inside?2:event.contacts,event.finger,p,last);
        if (hit.action!=front::Shortcut::none) {
            editor_zone=hit.zone;
            char message[96]; l10n::format(message,sizeof message,"@test_s_s",hit.dual?"@double":"@single",front::shortcut_names[unsigned(hit.action)]);
            notify(message); sound=Sound::confirm;
        }
        return;
    }
    if (!event.released || !event.tap) return;
    const auto p=event.point;
    if (HitBox{24,96,600,340}.contains(p)) {
        const int zone=front::touch_zone(settings.touch.layout,{(p.x-24)*960/600,(p.y-96)*544/340});
        if (zone>=0) editor_zone=zone;
        editor_section=0;
    }
    for (unsigned i=0;i<5;++i) if (HitBox{650.f+(i%2)*150,96.f+(i/2)*84,124,69}.contains(p)) {
        editor_layout(i); editor_section=1;
    }
    for (unsigned i=0;i<2;++i) if (HitBox{650.f+i*150,352,124,56}.contains(p)) {
        editor_gesture=i; editor_section=2; gesture_demo=last;
    }
    if (HitBox{650,414,274,28}.contains(p)) {
        settings.touch_shortcuts^=1; dirty=true; editor_section=5;
    }
    if (HitBox{24,450,600,84}.contains(p)) {
        editor_action=std::min(6u,unsigned((p.x-24)/85))+7*unsigned(p.y>=492);
        editor_section=3; editor_select();
    } else {
        const auto b=settings.touch.bindings[settings.touch.layout][editor_zone];
        editor_action=unsigned(editor_gesture?b.dual:b.single);
    }
    icon_selection.set(editor_action%7,last,duration(90000));
    icon_row.set(editor_action/7,last,duration(90000));
    sound=Sound::confirm;
}
void Menu::draw_touch_editor() const {
    const float alpha=editor_blend();
    const auto ink=[&](unsigned c){return opacity(c,alpha);};
    vita2d_draw_rectangle(638,0,322,544,ink(deep));
    text(heading,26,51,ink(cream),"@touchscreen_shortcuts");
    constexpr const char* focus_names[]{"@zone","@layout","@gesture","@shortcut","@test","@enable"};
    text(small,650,58,ink(sunflower),focus_names[editor_section]);
    text(small,26,79,ink(rose),editor_testing?"@test_layout_shortcuts_are_demonstrations_only":"@choose_a_zone_a_gesture_then_a_shortcut",false,590);
    const float blend=layout_animation.value(last);
    const unsigned layout=settings.touch.layout;
    const unsigned count=front::zone_count(layout),old_count=front::zone_count(old_layout);
    const auto changed=[&](unsigned zone,unsigned gesture) {
        return assignment_changed && layout==changed_layout && zone==changed_zone && gesture==changed_gesture &&
            last-assignment_changed<350000;
    };
    const auto bump=[&](unsigned zone,unsigned gesture) {
        return changed(zone,gesture) && settings.motion!=2?
            (settings.motion==1?.06f:.12f)*std::sin(progress(last,assignment_changed,settings.motion==1?175000:350000)*3.14159265f):0.f;
    };
    for (unsigned i=0;i<std::max(count,old_count);++i) {
        auto a=i<old_count?front::zone_rect(old_layout,i):front::ZoneRect{.5f,.5f,0,0};
        auto b=i<count?front::zone_rect(layout,i):front::ZoneRect{.5f,.5f,0,0};
        const float x=24+600*(a.x+(b.x-a.x)*blend),y=96+340*(a.y+(b.y-a.y)*blend);
        const float w=600*(a.w+(b.w-a.w)*blend),h=340*(a.h+(b.h-a.h)*blend);
        const bool selected=i==editor_zone && i<count;
        vita2d_draw_rectangle(x+2,y+2,std::max(0.f,w-4),std::max(0.f,h-4),opacity(selected?sunflower:deep,alpha*(selected?.14f:.25f)));
        if (selected) for (unsigned glow=1;glow<=3;++glow) {
            const float pulse=settings.motion==2?0:.05f*std::sin(last/180000.f);
            const auto color=opacity(sunflower,alpha*(.1f+pulse)/glow);
            vita2d_draw_rectangle(x,y,w,glow*2,color); vita2d_draw_rectangle(x,y+h-glow*2,w,glow*2,color);
        }
        const auto color=ink(selected?sunflower:cream);
        vita2d_draw_line(x,y,x+w,y,color); vita2d_draw_line(x+w,y,x+w,y+h,color);
        vita2d_draw_line(x+w,y+h,x,y+h,color); vita2d_draw_line(x,y+h,x,y,color);
        if (i<count && blend>.5f && w>=240 && h>=90) {
            const auto binding=settings.touch.bindings[layout][i];
            const float card_h=std::clamp(h-24,76.f,104.f),card_w=std::min(124.f,w/2-20);
            const float card_y=y+(h-card_h)/2;
            const float icon_scale=1.55f+.4f*std::clamp((h-113)/57,0.f,1.f);
            for (unsigned gesture=0;gesture<2;++gesture) {
                const float cx=x+w*(gesture?.75f:.25f),left=cx-card_w/2;
                const bool flash=changed(i,gesture),focused=selected && editor_gesture==gesture;
                draw_card(left,card_y,card_w,card_h,opacity(deep,alpha*(selected?.92f:.82f)));
                if (flash || focused) {
                    const auto border=opacity(sunflower,alpha*(flash?.95f:.6f));
                    vita2d_draw_rectangle(left,card_y,card_w,2,border);
                    vita2d_draw_rectangle(left,card_y+card_h-2,card_w,2,border);
                }
                gesture_icon(cx-40,card_y+16,gesture,5,ink(rose));
                text(metadata,cx-24,card_y+22,ink(cream),gesture?"@double_tap":"@single_tap",false,card_w-42);
                shortcut_icon(gesture?binding.dual:binding.single,cx,card_y+card_h*.63f,
                    icon_scale*(1+bump(i,gesture)),ink(flash || focused?sunflower:cream));
            }
        }
    }
    for (unsigned i=0;i<5;++i) {
        const float x=650+(i%2)*150,y=96+(i/2)*84;
        draw_card(x-3,y-3,130,75,ink(i==layout?sunflower:burgundy));
        vita2d_draw_rectangle(x,y,124,69,ink(deep));
        for (unsigned j=0;j<front::zone_count(i);++j) {
            const auto r=front::zone_rect(i,j);
            const float l=x+r.x*124,t=y+r.y*69,w=r.w*124,h=r.h*69;
            vita2d_draw_line(l,t,l+w,t,ink(cream)); vita2d_draw_line(l,t,l,t+h,ink(cream));
        }
    }
    draw_card(800,264,124,69,ink(editor_testing?sunflower:burgundy));
    shortcut_icon(front::Shortcut::fps,862,285,1,ink(editor_testing?deep:cream));
    text(small,810,316,ink(editor_testing?deep:cream),editor_testing?"@stop_test":"@test_layout",false,104);
    for (unsigned i=0;i<2;++i) {
        const float x=650+i*150;
        const bool flash=changed(editor_zone,i);
        draw_card(x,352,124,56,ink(editor_gesture==i?cream:burgundy));
        gesture_icon(x+16,363,i,5,ink(editor_gesture==i?deep:cream));
        text(metadata,x+33,370,ink(editor_gesture==i?deep:cream),i?"@double_tap":"@single_tap",false,86);
        const auto binding=settings.touch.bindings[layout][editor_zone];
        shortcut_icon(i?binding.dual:binding.single,x+62,389,1.35f*(1+bump(editor_zone,i)),
            ink(editor_gesture==i?deep:flash?sunflower:cream));
        if (flash) vita2d_draw_rectangle(x,406,124,2,ink(sunflower));
    }
    if (last-gesture_demo<1400000 && settings.motion!=2) {
        const float phase=float((last-gesture_demo)%(editor_gesture?600000:900000))/(editor_gesture?600000:900000);
        touch_ring(666+editor_gesture*150,363,6+phase*6,opacity(sunflower,alpha*(1-phase)));
    }
    draw_card(650,414,274,28,ink(burgundy));
    text(small,663,435,ink(cream),settings.touch_shortcuts?"@gameplay_shortcuts_on":"@gameplay_shortcuts_off");
    draw_card(25+icon_selection.value(last)*85,450+icon_row.value(last)*42,80,38,ink(cream));
    for (unsigned i=0;i<14;++i) {
        const float x=65+(i%7)*85,y=469+(i/7)*42;
        shortcut_icon(front::Shortcut(i),x,y,1,ink(i==editor_action?deep:cream));
    }
    constexpr const char* captions[]{"@none","@menu","@fast_fwd","@ff_speed","@wide","@scale","@shader",
        "@color","@audio","@save_menu","@load_menu","@quick_save","@quick_load","@fps"};
    const auto* caption=captions[editor_action];
    const float caption_width=l10n::current()?std::min(80.f,measure(metadata,caption)):measure(metadata,caption);
    text(metadata,65+(editor_action%7)*85-caption_width/2,490+(editor_action/7)*42,ink(sunflower),caption,false,80);
    const auto selected=settings.touch.bindings[layout][editor_zone];
    gesture_icon(660,455,false,5,ink(rose));
    text(metadata,682,462,ink(cream),front::shortcut_names[unsigned(selected.single)],false,242);
    gesture_icon(660,480,true,5,ink(rose));
    text(metadata,682,487,ink(cream),front::shortcut_names[unsigned(selected.dual)],false,242);
    text(small,650,517,ink(sunflower),front::shortcut_names[editor_action],false,274);
    text(metadata,650,80,ink(rose),"@l_r_focus_triangle_gesture");
    text(metadata,650,537,ink(rose),"@square_test_circle_back");
}

void Menu::panel_page(Page shown,float x,float alpha,float focus,float focus_lift,unsigned active) const {
    if (alpha<=0) return;
    const auto tint=[&](unsigned c) { return opacity(c,alpha); };
    const int step=row_step(shown);
    const int h=shown==Page::load && active==5?34:row_height(shown);
    const float left=x+26;
    const float y=88+step*focus;
    const float press=progress(last,confirm_start,duration(100000));
    const float feedback=confirm_start && press<1?std::sin(press*3.14159265f):0;
    const float inset=settings.motion==0?3*feedback:0;
    text(heading,left,60,tint(cream),titles[unsigned(shown)]);
    vita2d_draw_rectangle(left,77,362,1,tint(rose));
    if (shown==Page::credits) {
        warning_paragraph(116-credits_y,developer_note,opacity(rose,alpha*.85f),0,true,left,346,.8f,true);
        float baseline=92+credit_note_height()-credits_y;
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
        char value[192]{};
        const char* label_text=nullptr;
        float slider=-1;
        int toggle=-1;
        const float top=88+step*i;
        const float highlight=std::max(0.f,1-std::abs(focus-i));
        const bool focused=highlight>=.5f;
        const auto primary=tint(focused?deep:cream), secondary=tint(focused?burgundy:rose);
        switch(shown) {
        case Page::home: {
            constexpr const char* labels[]{"@resume_game","@save_state","@load_state","@display","@controls","@audio","@system","@credits","@exit_game"};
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
            if(shown==Page::load && i==5){
                text(small,left+12,top+23,primary,"@confirm_before_loading",false,270);
                const float p=shown==page && active==i?switch_fill.value(last):float(settings.confirm_before_loading);
                draw_card(left+297,top+9,48,17,secondary);
                vita2d_draw_fill_circle(left+306+p*30,top+17,6,primary);
                continue;
            }
            const auto& item=slots[i];
            const float raised=top-std::max(0.f,1-std::abs(focus_lift-i))*(settings.motion==0?3:0);
            char date[36]="@empty";
            if (item.occupied) l10n::format(date,sizeof date,"@unreadable");
            if (item.time) {
                const auto time=static_cast<std::time_t>(item.time);
                if (const auto* stamp=std::localtime(&time)) std::strftime(date,sizeof date,"%Y-%m-%d %H:%M",stamp);
            }
            l10n::format(value,sizeof value,"%02u",i+1);
            text(number,left+13,raised+39,primary,value);
            text(label,left+58,raised+28,primary,item.occupied?"@saved_game":"@empty_slot");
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
            constexpr const char* labels[]{"@display_mode","@screen_scale","@texture_filter","@cinematic_borders","@menu_style","@motion_effects",
                "@shader","@gba_color_correction","@shader_intensity","@gpu_boost"};
            constexpr const char* motion[]{"@full","@reduced","@off"};
            const char* options[]{settings.enhanced?"@enhanced":"@normal",settings.fullscreen?"@fullscreen":"3x",
                settings.linear?"@linear":"@nearest","",settings.menu_style?"@overlay":"@integrated",motion[settings.motion],
                settings.shader?shaders[settings.shader]:"@off","","",settings.gpu_boost==0?"@ask":settings.gpu_boost==1?"@automatic":"@off"};
            label_text=labels[i]; l10n::format(value,sizeof value,"%s",options[i]);
            if (i==3) toggle=settings.borders;
            if (i==7) toggle=settings.gba_color;
            if (i==8) {
                slider=settings.shader_intensity/100.f;
                l10n::format(value,sizeof value,"%u%%",unsigned(settings.shader_intensity));
            }
            break;
        }
        case Page::controls: {
            constexpr const char* labels[]{"@button_mappings","@left_stick_movement","@deadzone","@right_stick_shortcuts","@restore_controls",
                "@touch_menu_navigation","@touchscreen_shortcuts"};
            label_text=labels[i];
            if (i==1) toggle=settings.analog;
            if (i==2) {
                l10n::format(value,sizeof value,"%u%%",settings.deadzone*100/128);
                slider=(settings.deadzone-16)/96.f;
            }
            if (i==3) l10n::format(value,sizeof value,"%s",settings.shortcuts==0?"@off":settings.shortcuts==1?"@mode_scale":"@scale_mode");
            if (i==5) toggle=settings.touchscreen;
            if (i==6) l10n::format(value,sizeof value,"@edit");
            break;
        }
        case Page::mapping: {
            label_text=actions[i];
            const auto key=settings.mapping[i];
            const bool conflict=shared_actions(i)!=0;
            const auto ink=conflict?tint(RGBA8(231,68,66,255)):primary;
            if (conflict) {
                const float wx=left+269,wy=top+15;
                vita2d_draw_line(wx,wy-7,wx-7,wy+6,ink);
                vita2d_draw_line(wx-7,wy+6,wx+7,wy+6,ink);
                vita2d_draw_line(wx+7,wy+6,wx,wy-7,ink);
                vita2d_draw_line(wx,wy-2,wx,wy+1,ink);
                vita2d_draw_fill_circle(wx,wy+4,1,ink);
            }
            if ((key>=2 && key<=3) || (key>=8 && key<=9))
                text(metadata,left+346,top+23,ink,names[key],true);
            else vita_glyph(key,left+338,top+15,ink);
            break;
        }
        case Page::audio: {
            constexpr const char* labels[]{"@game_volume","@menu_music","@menu_music_volume","@menu_sound_effects","@sound_effects_volume",
                "@fast_forward_audio","@fast_forward_volume","@confirmation_sound"};
            label_text=labels[i];
            if (i==1 || i==3) toggle=i==1?settings.menu_music:settings.menu_effects;
            else if (i==5) l10n::format(value,sizeof value,"%s",settings.fast_audio?"@accelerated":"@muted");
            else if (i==7) l10n::format(value,sizeof value,"%s",settings.confirmation_sound?"@alternate":"@original");
            else {
                const unsigned gain=i==2?settings.music_volume:i==4?settings.effects_volume:
                    i==6?settings.fast_volume:settings.mute?0:settings.volume;
                l10n::format(value,sizeof value,"%u%%",gain);
                slider=gain/100.f;
            }
            break;
        }
        case Page::system: {
            constexpr const char* labels[]{"@restart_game","@exit_game","@fps_display","@diagnostics","@startup_intro","@restore_defaults",
                "@fast_forward_speed","@fast_forward_frameskip","@auto_resume","@auto_save_interval","@auto_save_notifications","@language"};
            label_text=labels[i];
            if (i==2) toggle=settings.fps;
            if (i==3) toggle=settings.diagnostics;
            if (i==4) toggle=settings.startup_intro;
            if (i==6) l10n::format(value,sizeof value,"%ux",unsigned(settings.fast_speed));
            if (i==7) {
                constexpr const char* modes[]{"@automatic","@aggressive","@off"};
                l10n::format(value,sizeof value,"%s",modes[settings.fast_frameskip]);
            }
            if (i==8) {
                constexpr const char* modes[]{"@off","@ask_on_startup","@automatic"};
                l10n::format(value,sizeof value,"%s",modes[settings.auto_resume]);
            }
            if (i==9) {
                l10n::format(value,sizeof value,"%s",intervals[settings.auto_interval]);
                slider=settings.auto_interval/6.f;
            }
            if (i==10) toggle=settings.auto_notifications;
            if(i==11)l10n::format(value,sizeof value,"%s",l10n::language_names[settings.language]);
            break;
        }
        case Page::confirm: case Page::credits: case Page::touch: return;
        }
        const float baseline=top+(shown==Page::mapping?23:shown==Page::system?25:29);
        const bool disabled=shown==Page::system && (i==9||i==10) && !settings.auto_resume;
        text(shown==Page::home?label:shown==Page::system && i==7?small:compact,left+(shown==Page::home?38:14),baseline,
             disabled?opacity(rose,alpha*.4f):primary,label_text,false,*value?185.f:toggle>=0?270.f:slider>=0?205.f:320.f);
        if (*value) text(shown==Page::mapping?metadata:small,left+346,
            shown==Page::system && i==9?top+15:baseline,disabled?opacity(rose,alpha*.4f):secondary,value,true,140.f);
        if (toggle>=0) {
            const float p=shown==page && active==i?switch_fill.value(last):float(toggle);
            draw_card(left+297,top+13,48,17,disabled?opacity(rose,alpha*.15f):tint(focused?rose:deep));
            vita2d_draw_fill_circle(left+306+p*30,top+21,6,disabled?opacity(rose,alpha*.3f):tint(focused?burgundy:sunflower));
        }
        if (slider>=0) {
            if (shown==page && active==i) slider=slider_fill.value(last);
            const float start=x+slider_offset(shown);
            const float width=slider_width(shown);
            const float sy=shown==Page::system?top+26:top+21;
            const auto ink=disabled?opacity(rose,alpha*.3f):secondary;
            vita2d_draw_rectangle(start,sy,width,3,tint(focused?rose:deep));
            vita2d_draw_rectangle(start,sy,width*slider,3,disabled?ink:tint(focused?berry:sunflower));
            vita2d_draw_fill_circle(start+width*slider,sy+1,4,ink);
        }
    }
}

void Menu::draw() {
    if(showing_language_choice()){draw_language_choice();return;}
    if(showing_hq_warning()){draw_hq_warning();return;}
    validate_editor();
    if (showing_resume()) { draw_resume(); return; }
    if (position<=0 || !atlas) return;
    if (editor_blend()>.001f && (page==Page::touch || editor_blend()>.5f)) { draw_touch_editor(); return; }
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
        const bool manual_load=confirmation==Action::load && !gpu_prompt_style && mapping_dialog==MappingDialog::none;
        const float action_top=manual_load?101:89;
        const char* verb=manual_load?"@load_this_save_state":confirmation==Action::quick_load?"@load_quick_save":confirmation==Action::save?"@overwrite_slot":confirmation==Action::erase?"@delete_slot_56":
            confirmation==Action::restart?"@restart_game_150":"@exit_game_73";
        const char* note=confirmation==Action::quick_load?"@current_progress_will_be_replaced":confirmation==Action::save?"@this_replaces_the_current_state":confirmation==Action::erase?
            "@this_removes_the_saved_state":confirmation==Action::restart?"@unsaved_progress_will_be_lost":"@your_battery_save_will_be_kept";
        if (gpu_prompt_style) {
            text(label,left+20,top+24,opacity(deep,a),"@boost_gpu_for_this_shader");
            char clocks[80];l10n::format(clocks,sizeof clocks,"@current_d_mhz_recommended_d_mhz",gpu_current,gpu_recommended);
            text(metadata,left+20,top+49,opacity(deep,a),clocks);
            text(metadata,left+20,top+73,opacity(burgundy,a),"@higher_gpu_clocks_use_more_battery");
        } else if (mapping_dialog==MappingDialog::capture) {
            text(small,left+20,top+24,opacity(deep,a),"@press_the_button_you_want_to_assign");
            text(compact,left+20,top+49,opacity(deep,a),actions[confirmation_row]);
            char current[64];
            l10n::format(current,sizeof current,"@current_s",names[settings.mapping[confirmation_row]]);
            text(small,left+20,top+73,opacity(burgundy,a),current);
        } else if (mapping_dialog==MappingDialog::conflict) {
            unsigned first=0,count=0;
            for (unsigned i=0;i<settings.mapping.size();++i)
                if (i!=confirmation_row && settings.mapping[i]==pending_button) {
                    if (!count) first=i;
                    ++count;
                }
            char line[192];
            l10n::format(line,sizeof line,"@s_is_already_assigned_to",names[pending_button]);
            text(small,left+20,top+24,opacity(deep,a),line);
            if (count>1) l10n::format(line,sizeof line,"@s_u_others",actions[first],count-1);
            else l10n::format(line,sizeof line,"%s.",actions[first]);
            text(small,left+20,top+48,opacity(burgundy,a),line);
            l10n::format(line,sizeof line,"@assign_it_to_s_as_well",actions[confirmation_row]);
            text(small,left+20,top+73,opacity(deep,a),line);
            bool guest=confirmation_row<10,shortcut=confirmation_row>=10;
            for (unsigned i=0;i<settings.mapping.size();++i) if (settings.mapping[i]==pending_button) {
                guest|=i<10;
                shortcut|=i>=10;
            }
            if (guest && shortcut)
                text(metadata,left+20,top+195,opacity(burgundy,a),"@warning_also_runs_a_frontend_shortcut");
        } else if(manual_load){
            text(label,left+20,top+38,opacity(deep,a),verb,false,w-40);
            warning_paragraph(top+64,"@manual_load_progress_warning",opacity(burgundy,a),0,true,left+20,w-40,.8f);
        } else {
            text(heading,left+20,top+43,opacity(deep,a),verb);
            text(small,left+20,top+73,opacity(burgundy,a),note);
        }
        const float pick=opening?focus:0;
        if (mapping_dialog==MappingDialog::capture)
            text(small,left+20,top+118,opacity(burgundy,a),"@tap_cancel_or_close_with_start_select");
        else {
            draw_card(left+13,top+action_top+pick*48,w-26,42,opacity(burgundy,a));
            text(label,left+27,top+action_top+29,opacity(pick<.5f?cream:deep,a),
                manual_load?"@load_state":gpu_prompt_style?"@boost_gpu":mapping_dialog==MappingDialog::conflict?"@assign_anyway":"@confirm");
        }
        if (mapping_dialog==MappingDialog::capture)
            draw_card(left+13,top+137,w-26,42,opacity(burgundy,a));
        text(label,left+27,top+action_top+77,opacity(pick>=.5f?cream:deep,a),gpu_prompt_style?"@keep_current_clock":"@cancel");
    } else {
        if (t<1) panel_page(outgoing,x-distance*blend,1-blend,outgoing_row,outgoing_row,outgoing_row);
        panel_page(page,x+distance*(1-blend),blend,focus,lift.value(last),row);
    }

    const bool toast=status && last-toast_start<2700000;
    if (page==Page::mapping && !busy && !toast) {
        unsigned conflicts=0;
        for (unsigned i=0;i<settings.mapping.size();++i) conflicts|=shared_actions(i);
        if (conflicts) {
            char others[128]{};
            const auto shared=shared_actions(row);
            const bool shortcut=(row<10 && (shared&0xc00)) || (row>=10 && (shared&0x3ff));
            l10n::format(others,sizeof others,"%s",shortcut?"@shortcut_conflict":"@also");
            bool first=true;
            for (unsigned i=0;i<settings.mapping.size();++i) if (shared&(1u<<i)) {
                const auto used=std::strlen(others);
                if (used+std::strlen(l10n::tr(actions[i]))+5>=sizeof others || measure(metadata,others)>265) { std::strcat(others," ..."); break; }
                l10n::format(others+used,sizeof others-used,"%s%s",first?"":", ",actions[i]);
                first=false;
            }
            if (shared) text(metadata,x+26,482,sunflower,others);
            text(metadata,x+26,501,rose,"@shared_buttons_trigger_every_assignment");
        }
    }
    if (page==Page::home && !busy && !toast) {
        constexpr const char* tips[]{"@return_to_your_game","@capture_your_progress","@return_to_a_saved_moment",
            "@adjust_the_picture_and_menu","@make_the_buttons_yours","@mix_game_and_menu_audio","@manage_the_application","@meet_the_people_behind_it","@close_mother_3"};
        text(small,x+26,490,rose,tips[row]);
    }
    if (busy || toast) {
        const bool success=status && std::strcmp(status,"@complete")==0;
        const float a=busy?1:entering(progress(last,toast_start,duration(180000)));
        const float shake=settings.motion==0 && !busy && !success
            ? std::sin(progress(last,toast_start,160000)*19.f)*4*(1-progress(last,toast_start,160000)) : 0;
        const float left=x+26+shake+(settings.motion==0?12*(1-a):0);
        draw_card(left,461,362,35,opacity(deep,a));
        text(small,left+11,485,opacity(success?sunflower:cream,a),busy?"@working":status);
    }
    const float gx=footer(0).x+6;
    const bool capturing=page==Page::confirm && mapping_dialog==MappingDialog::capture;
    if (capturing) {
        text(small,x+26,524,cream,"@physical_buttons_assign_touch_cancels");
    } else if (page==Page::credits) {
        vita_glyph(4,gx,515,cream);
        text(small,gx+17,524,cream,"@scroll");
    } else {
        vita_glyph(0,gx,518,cream);
        text(small,gx+17,524,cream,"@select");
    }
    if (!capturing) {
        vita_glyph(1,footer(1).x+12,518,cream);
        text(small,footer(1).x+29,524,cream,"@back");
    }
    if (page==Page::save || (page==Page::load && row<slots.size())) {
        vita_glyph(10,footer(2).x+9,518,cream);
        text(small,footer(2).x+26,524,cream,"@delete_slot");
    }
    if (clipped) vita2d_disable_clipping();
}

void Menu::draw_fps(float fps) const {
    if (!settings.fps || showing_hq_warning()) return;
    char value[28];
    l10n::format(value,sizeof value,"@1f_fps",fps);
    text(metadata,14,speed_badge.value(last)>0?74:22,cream,value);
}

int Menu::row_step(Page shown) {
    return shown==Page::display?38:shown==Page::system?32:shown==Page::save || shown==Page::load?72:shown==Page::mapping?32:
        shown==Page::home || shown==Page::display || shown==Page::system?43:47;
}
int Menu::row_height(Page shown) {
    return shown==Page::display?36:shown==Page::system?30:shown==Page::save || shown==Page::load?65:shown==Page::mapping?30:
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
    if (page==Page::system && row==9 && settings.auto_resume) return &settings.auto_interval;
    return nullptr;
}
float Menu::slider_offset(Page shown) { return shown==Page::audio?276:234; }
float Menu::slider_width(Page shown) { return shown==Page::audio?44:shown==Page::system?112:80; }
Action Menu::touch(const front::TouchEvent& event) {
    if(showing_language_choice()){
        if(event.released && event.tap && event.point.x>=269 && event.point.x<=683){
            if(language_stage==1 && event.point.y>=248 && event.point.y<354){language_row=event.point.y>=306;return input(SCE_CTRL_CROSS);}
            if(language_stage==2)return input(SCE_CTRL_CROSS);
        }
        return Action::none;
    }
    if(showing_hq_warning()){
        const float buttons=hq_warning_buttons();
        if(hq_prompt && hq_armed && event.released && event.tap && event.point.x>=80 && event.point.x<=880){
            if(event.point.y>=buttons && event.point.y<buttons+44){hq_row=0;return input(SCE_CTRL_CROSS);}
            if(event.point.y>=buttons+50 && event.point.y<buttons+90){hq_row=1;return input(SCE_CTRL_CROSS);}
        }
        return Action::none;
    }
    validate_editor();
    if (page==Page::touch && open && !busy) { editor_touch(event); return Action::none; }
    if (showing_resume()) {
        if (resume_prompt && event.released && event.tap &&
            event.point.x>=285 && event.point.x<=675 && event.point.y>=326 && event.point.y<422) {
            resume_choice=event.point.y>=374;
            return input(SCE_CTRL_CROSS);
        }
        return Action::none;
    }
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
    if(page==Page::load && hit==5 && y>=482)hit=-1;
    if (page==Page::confirm) {
        const float local=event.point.y-bounds.modal_y;
        const float action_top=confirmation==Action::load && !gpu_prompt_style && mapping_dialog==MappingDialog::none?101:89;
        hit=event.point.x>=bounds.modal_x+13 && event.point.x<=bounds.modal_x+bounds.modal_w-13?
            (local>=action_top && local<action_top+42?0:local>=action_top+48 && local<action_top+90?1:-1):-1;
        if (mapping_dialog==MappingDialog::capture && hit==0) hit=-1;
    }
    if (event.pressed) {
        touch_down=true; touch_page=page; touch_row=hit;
        touch_last_y=y; touch_time=last;
        if (page==Page::credits && inside && y>=88 && y<490) {
            credits_drag=true; credits_inertia=scroll_speed=scroll_target=0;
        }
        if (hit>=0) {
            row=unsigned(hit);if((page==Page::save || page==Page::load) && row<slots.size())slot=row;
            confirm_start=last;
        }
    }
    if (!touch_down || touch_page!=page) return Action::none;
    if (credits_drag) {
        if (event.held || event.released) {
            const float delta=touch_last_y-y;
            if (event.held && last>touch_time) {
                credits_inertia=std::clamp(delta*1000000.f/(last-touch_time),-700.f,700.f);
                credits_y=std::clamp(credits_y+delta,0.f,credits_length()+credit_note_height()-315.f);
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
        if (slider_drag) sound=Sound::navigate;
    }
    if (value && slider_drag && touch_row==int(row) && event.held) {
        const float span=slider_width(page);
        const float fraction=std::clamp((x-slider_left)/span,0.f,1.f);
        const unsigned next=page==Page::system?unsigned(std::round(fraction*6)):page==Page::controls?16+unsigned(std::round(fraction*12))*8:
            unsigned(std::round(fraction*20))*5;
        if (*value!=next || (page==Page::audio && row==0 && settings.mute)) {
            *value=next;
            if (page==Page::audio && row==0) settings.mute=0;
            dirty=true;
            sound=Sound::navigate;
        }
    }
    if (!event.released) return Action::none;
    touch_down=false;
    if (!event.tap) return Action::none;
    if (footer(1).contains(event.point)) return input(SCE_CTRL_CIRCLE);
    if (footer(2).contains(event.point) && (page==Page::save || page==Page::load)) return input(SCE_CTRL_SQUARE);
    if (footer(0).contains(event.point) && page!=Page::credits) return input(SCE_CTRL_CROSS);
    if (hit<0 || hit!=touch_row) return Action::none;
    if (page==Page::confirm && mapping_dialog==MappingDialog::capture && hit==1) {
        finish_mapping(false);
        return Action::none;
    }
    if (slider_drag) { slider_drag=false; return Action::none; }
    return input(SCE_CTRL_CROSS);
}
}
