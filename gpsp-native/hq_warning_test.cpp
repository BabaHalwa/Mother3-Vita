// SPDX-License-Identifier: GPL-2.0-only
#include "quick_menu.h"
#include "localization.h"
#include <cassert>
#include <cstring>
#include <cstdio>
extern bool record;
int main(){
    std::uint64_t now=1000000;
    unsigned tested=0;
    for(const auto& variant:roms::variants){
        for(unsigned method=0;method<4;++method){
            quick::Menu menu;assert(menu.init());roms::active=&variant;
            menu.settings.motion=method%3;menu.settings.volume=37;menu.settings.fps=1;
            const auto settings=menu.settings;
            l10n::select(0,variant.language);menu.animate(now+=1000000);
            assert(menu.show_hq_warning()==variant.hq);
            if(!variant.hq){assert(!menu.showing_hq_warning());menu.shutdown();continue;}
            assert(menu.showing_hq_warning());menu.animate(now+=200000);menu.animate(now+=200000);
            assert(menu.hq_warning_buttons()+130<=544);
            if(method==0){
                std::printf("DRAW %u\n",unsigned(variant.language));record=true;menu.draw();menu.draw_fps(59.73f);record=false;std::puts("END_DRAW");
            }else menu.draw();
            front::TouchEvent neutral;
            // Buttons held over startup and repeated held samples cannot confirm.
            for(unsigned i=0;i<3;++i)assert(menu.hq_warning_input(SCE_CTRL_CROSS,neutral)==quick::Action::none);
            front::TouchEvent finger;finger.contacts=1;
            assert(menu.hq_warning_input(0,finger)==quick::Action::none);
            finger.contacts=0;finger.released=finger.tap=true;finger.point={300,menu.hq_warning_buttons()+22};
            assert(menu.hq_warning_input(0,finger)==quick::Action::none);
            assert(menu.showing_hq_warning());
            assert(menu.hq_warning_input(0,neutral)==quick::Action::none);
            quick::Action result;
            if(method==0){result=menu.hq_warning_input(SCE_CTRL_CROSS,neutral);assert(result==quick::Action::exit);}
            else if(method==1){result=menu.hq_warning_input(0,finger);assert(result==quick::Action::exit);}
            else if(method==2){
                // Re-arm after suspend: a held back button must also be released.
                menu.reset_hq_warning_input();assert(menu.hq_warning_input(SCE_CTRL_CIRCLE,neutral)==quick::Action::none);
                menu.hq_warning_input(0,neutral);menu.hq_warning_input(SCE_CTRL_DOWN,neutral);menu.hq_warning_input(0,neutral);
                result=menu.hq_warning_input(SCE_CTRL_CROSS,neutral);assert(result==quick::Action::resume);
            }else {finger.point.y=menu.hq_warning_buttons()+68;result=menu.hq_warning_input(0,finger);assert(result==quick::Action::resume);}
            assert(menu.take_sound()==quick::Sound::confirm);
            assert(menu.take_sound()==quick::Sound::none);
            assert(menu.hq_warning_input(SCE_CTRL_CROSS,neutral)==quick::Action::none);
            menu.animate(now+=1);menu.animate(now+=300000);assert(!menu.showing_hq_warning());
            assert(!menu.show_hq_warning()); // Once per launch, not once per scene.
            assert(!std::memcmp(&menu.settings,&settings,sizeof settings)&&!menu.dirty);
            menu.shutdown();++tested;
        }
    }
    // A first-time language choice must finish before the HQ warning is allowed.
    quick::Menu menu;assert(menu.init());menu.settings.motion=2;
    for(const auto& v:roms::variants)if(v.language==roms::Language::es&&v.hq)roms::active=&v;
    menu.animate(now+=1000000);assert(menu.show_language_choice());assert(!menu.show_hq_warning());
    menu.input(SCE_CTRL_CROSS);assert(l10n::current()==unsigned(roms::Language::es));
    menu.animate(now+=4000000);assert(!menu.showing_language_choice());assert(menu.show_hq_warning());
    menu.hq_warning_input(0,{});assert(menu.hq_warning_input(SCE_CTRL_CIRCLE,{})==quick::Action::exit);
    assert(menu.take_sound()==quick::Sound::cancel);menu.shutdown();
    quick::Menu nav;assert(nav.init());nav.settings.motion=2;
    l10n::select(1,roms::Language::en);nav.open_page(quick::Page::audio);nav.animate(now+=1000000);nav.take_sound();
    nav.input(SCE_CTRL_LEFT);assert(nav.take_sound()==quick::Sound::navigate);assert(nav.take_sound()==quick::Sound::none);
    nav.input(SCE_CTRL_CROSS);assert(nav.take_sound()==quick::Sound::confirm);assert(nav.take_sound()==quick::Sound::none);
    front::TouchEvent tap;tap.point={760,110};tap.pressed=tap.held=true;nav.touch(tap);assert(nav.take_sound()==quick::Sound::none);
    tap.pressed=tap.held=false;tap.released=tap.tap=true;nav.touch(tap);assert(nav.take_sound()==quick::Sound::confirm);assert(nav.take_sound()==quick::Sound::none);
    nav.input(SCE_CTRL_CIRCLE);assert(nav.take_sound()==quick::Sound::cancel);
    nav.open_page(quick::Page::credits);nav.animate(now+=1000000);std::puts("DRAW credits");record=true;nav.draw();record=false;std::puts("END_DRAW");
    for(unsigned i=0;i<280;++i){nav.scroll_input(SCE_CTRL_DOWN,0);nav.animate(now+=100000);nav.draw();}
    for(unsigned i=0;i<280;++i){nav.scroll_input(SCE_CTRL_UP,0);nav.animate(now+=100000);nav.draw();}
    std::puts("DRAW credits-return");record=true;nav.draw();record=false;std::puts("END_DRAW");nav.shutdown();
    std::printf("PASS: %u HQ controller/touch/motion cases; eight Standard bypasses; startup/suspend release guards; language precedence; unchanged settings; one warning per launch\n",tested);
}
