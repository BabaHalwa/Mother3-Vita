// SPDX-License-Identifier: GPL-2.0-only
#include "quick_menu.h"
#include "localization.h"
#include "persistence.h"
#include <cassert>
#include <filesystem>
#include <cstdio>
#include <zlib.h>
int main(){
 std::filesystem::create_directories("ux0:data/mother3");
 quick::Menu menu;assert(menu.init());menu.settings.motion=2;
 std::uint64_t now=1000000;menu.animate(now);
 for(const auto& v:roms::variants)if(v.language==roms::Language::en){roms::active=&v;assert(!menu.show_language_choice());}
 for(unsigned lang=1;lang<8;++lang){
  for(const auto& v:roms::variants)if(unsigned(v.language)==lang&&!v.hq)roms::active=&v;
  assert(menu.show_language_choice());menu.animate(now+=300000);menu.draw();
  menu.input(SCE_CTRL_CIRCLE);assert(menu.settings.needs_language_choice(lang));
  const bool native=lang%2==0;
  if(lang<4){if(!native)menu.input(SCE_CTRL_UP);menu.input(SCE_CTRL_CROSS);}
  else {
   front::TouchEvent tap;tap.point={400,native?330.f:270.f};tap.released=tap.tap=true;menu.touch(tap);
  }
  assert(menu.settings.language_choices[lang]==(native?2:1));
  assert(!menu.settings.needs_language_choice(lang)&&l10n::current()==(native?lang:0));
  menu.draw();menu.input(SCE_CTRL_CROSS);assert(menu.showing_language_choice());
  menu.animate(now+=3000000);assert(!menu.showing_language_choice());
  persistence::Job job;job.write_settings=true;job.settings=menu.settings;job.run();assert(job.settings_saved);
  quick::Settings restored;assert(persistence::load_settings(restored)&&restored.language_choices==menu.settings.language_choices);
  menu.settings=restored;
  for(const auto& v:roms::variants)if(unsigned(v.language)==lang){roms::active=&v;assert(!menu.show_language_choice());assert(menu.settings.interface_language(lang)==(native?0:1));}
 }
 // Manual overrides still take precedence, without forgetting per-language choices.
 menu.settings.language=4;for(unsigned lang=0;lang<8;++lang)assert(menu.settings.interface_language(lang)==4);
 menu.settings.language=0;assert(menu.settings.interface_language(1)==1&&menu.settings.interface_language(2)==0);
 // The previous 105-byte multilingual settings format migrates without resetting preferences.
 menu.settings.volume=37;
 const unsigned n=offsetof(quick::Settings,language_choices);
 struct Header{unsigned magic,version,size,checksum;}h{0x43334d56,1,n,static_cast<unsigned>(crc32(0,reinterpret_cast<const Bytef*>(&menu.settings),n))};
 auto*f=std::fopen("ux0:data/mother3/settings.dat","wb");assert(f);std::fwrite(&h,sizeof h,1,f);std::fwrite(&menu.settings,n,1,f);std::fclose(f);
 quick::Settings migrated;assert(persistence::load_settings(migrated)&&migrated.volume==37&&migrated.language==0&&migrated.needs_language_choice(1)&&!migrated.needs_language_choice(0));
 migrated.language_choices[3]=255;assert(!migrated.valid());assert(migrated.repair_touch()&&migrated.volume==37&&migrated.language_choices[3]==0);
 menu.shutdown();puts("Seven first-run languages; English bypass; controller/touch confirmation; localized messages; Standard/HQ/restart persistence; manual overrides and old-settings migration passed");
}
