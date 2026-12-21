// SPDX-License-Identifier: GPL-2.0-only
#include "quick_menu.h"
#include <cassert>
#include <cstddef>
#include <cstdio>
int main(){
 quick::Menu menu;assert(menu.init());menu.settings.motion=2;
 menu.settings.shader=1;
 std::uint64_t now=1000000;auto tick=[&]{menu.animate(now+=300000);};tick();
 assert(menu.ask_gpu_boost(111,166));assert(menu.open);tick();menu.draw();
 assert(!menu.ask_gpu_boost(111,166)); // no repeated/restarted dialog
 menu.input(SCE_CTRL_CROSS);assert(menu.take_gpu_decision()==-1&&!menu.open&&menu.settings.shader==1);tick();
 assert(menu.ask_gpu_boost(111,166));tick();menu.input(SCE_CTRL_UP);menu.input(SCE_CTRL_CROSS);
 assert(menu.take_gpu_decision()==1&&!menu.open&&menu.take_sound()==quick::Sound::confirm);tick();
 menu.open_page(quick::Page::display);tick();assert(menu.ask_gpu_boost(166,222));tick();
 menu.input(SCE_CTRL_CIRCLE);assert(menu.take_gpu_decision()==-1&&menu.open);tick();
 // Ten Display rows including GPU Boost, stable IDs/cycle, no removed options.
 menu.settings.shader=0;menu.open_page(quick::Page::display);tick();for(int i=0;i<6;++i)menu.input(SCE_CTRL_DOWN);
 for(unsigned i=1;i<=10;++i){menu.input(SCE_CTRL_RIGHT);assert(menu.settings.shader==i%5);}
 for(int i=0;i<3;++i)menu.input(SCE_CTRL_DOWN);menu.input(SCE_CTRL_RIGHT);assert(menu.settings.gpu_boost==1);
 menu.input(SCE_CTRL_RIGHT);assert(menu.settings.gpu_boost==2);menu.input(SCE_CTRL_RIGHT);assert(menu.settings.gpu_boost==0);
 assert(menu.ask_gpu_boost(111,166));tick();menu.toggle();assert(!menu.open&&menu.take_gpu_decision()==-1);tick();
 menu.open_page(quick::Page::display);tick();assert(menu.ask_gpu_boost(111,166));tick();menu.cancel_gpu_prompt();assert(menu.take_gpu_decision()==-1);tick();
 // Touch the confirm / keep-clock rows using the same animated modal geometry.
 const auto tap=[&](float y){front::TouchEvent e;e.point={700,y};e.pressed=e.held=true;menu.touch(e);e.pressed=e.held=false;e.released=e.tap=true;menu.touch(e);tick();};
 assert(menu.ask_gpu_boost(111,166));tick();tap(250);assert(menu.take_gpu_decision()==1);
 assert(menu.ask_gpu_boost(111,166));tick();tap(300);assert(menu.take_gpu_decision()==-1);
 menu.settings.motion=0;tick();assert(menu.ask_gpu_boost(111,166));menu.animate(now+=50000);menu.draw();
 assert(!menu.ask_gpu_boost(111,166));menu.cancel_gpu_prompt();tick();
 for(unsigned i=5;i<8;++i){quick::Settings s;s.shader=i;s.volume=37;s.enhanced=0;assert(s.repair_touch());assert(s.shader==0&&s.volume==37&&!s.enhanced&&s.valid());}
 printf("GPU prompt/cancel/menu navigation, stable shader identities and settings repair passed; settings size=%zu old=%zu\n",sizeof(quick::Settings),offsetof(quick::Settings,gpu_boost));
 menu.shutdown();
}
