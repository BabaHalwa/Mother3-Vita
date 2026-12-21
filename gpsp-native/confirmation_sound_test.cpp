// SPDX-License-Identifier: GPL-2.0-only
#include "quick_menu.h"
#include "persistence.h"
#include "localization.h"
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <zlib.h>
int main(){
 std::filesystem::create_directories("ux0:data/mother3");
 quick::Settings old;old.volume=37;old.language_choices[2]=2;
 const unsigned previous_size=offsetof(quick::Settings,confirmation_sound);
 struct Header{unsigned magic,version,size,checksum;}h{0x43334d56,1,previous_size,static_cast<unsigned>(crc32(0,reinterpret_cast<const Bytef*>(&old),previous_size))};
 auto*f=std::fopen("ux0:data/mother3/settings.dat","wb");assert(f);std::fwrite(&h,sizeof h,1,f);std::fwrite(&old,previous_size,1,f);std::fclose(f);
 quick::Settings loaded;loaded.confirmation_sound=1;assert(persistence::load_settings(loaded));
 assert(loaded.confirmation_sound==0&&loaded.volume==37&&loaded.language_choices[2]==2);
 quick::Menu menu;assert(menu.init());menu.settings=loaded;menu.settings.motion=2;
 menu.open_page(quick::Page::audio);menu.animate(1000000);menu.take_sound();
 menu.input(SCE_CTRL_UP);assert(menu.take_sound()==quick::Sound::navigate);
 menu.input(SCE_CTRL_RIGHT);assert(menu.settings.confirmation_sound==1&&menu.dirty);assert(menu.take_sound()==quick::Sound::confirm);assert(menu.take_sound()==quick::Sound::none);
 menu.input(SCE_CTRL_LEFT);assert(menu.settings.confirmation_sound==0);assert(menu.take_sound()==quick::Sound::confirm);
 front::TouchEvent tap;tap.point={760,438};tap.pressed=tap.held=true;menu.touch(tap);assert(menu.take_sound()==quick::Sound::none);
 tap.pressed=tap.held=false;tap.released=tap.tap=true;menu.touch(tap);assert(menu.settings.confirmation_sound==1);assert(menu.take_sound()==quick::Sound::confirm);assert(menu.take_sound()==quick::Sound::none);
 persistence::Job job;job.write_settings=true;job.settings=menu.settings;job.run();assert(job.settings_saved);
 quick::Settings restarted;assert(persistence::load_settings(restarted)&&restarted.confirmation_sound==1&&restarted.volume==37);
 restarted.confirmation_sound=255;assert(!restarted.valid());assert(restarted.repair_touch()&&restarted.confirmation_sound==0&&restarted.volume==37);
 assert(quick::Settings{}.confirmation_sound==0);
 for(unsigned lang=0;lang<8;++lang){l10n::select(lang+1,roms::Language::en);menu.draw();}
 menu.shutdown();puts("PASS: Original default and old-settings migration; controller/touch one-event previews; persistence/restart; invalid-choice repair; eight-language display");
}
