// SPDX-License-Identifier: GPL-2.0-only
#include "quick_menu.h"
#include "localization.h"
#include "persistence.h"
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <zlib.h>
extern bool record;
static front::TouchEvent touch(float y,bool released){front::TouchEvent e;e.point={760,y};e.pressed=e.held=!released;e.released=e.tap=released;return e;}
int main(){
 std::filesystem::create_directories("ux0:data/mother3");
 quick::Settings old;old.volume=37;old.confirmation_sound=1;
 const unsigned n=offsetof(quick::Settings,confirm_before_loading);
 struct Header{unsigned magic,version,size,checksum;}h{0x43334d56,1,n,static_cast<unsigned>(crc32(0,reinterpret_cast<const Bytef*>(&old),n))};
 auto*f=std::fopen("ux0:data/mother3/settings.dat","wb");assert(f);std::fwrite(&h,sizeof h,1,f);std::fwrite(&old,n,1,f);std::fclose(f);
 quick::Settings migrated;migrated.confirm_before_loading=0;assert(persistence::load_settings(migrated));assert(migrated.confirm_before_loading==1&&migrated.volume==37&&migrated.confirmation_sound==1);
 std::uint64_t now=1000000;
 for(unsigned lang=0;lang<8;++lang){
  quick::Menu m;assert(m.init());m.settings.motion=lang%3;m.settings.menu_style=lang%2;l10n::select(lang+1,roms::Language::en);
  for(auto& slot:m.slots)slot.occupied=true;
  for(unsigned i=0;i<5;++i){
   m.open_page(quick::Page::load);m.animate(now+=400000);
   for(unsigned step=0;step<i;++step)m.input(SCE_CTRL_DOWN);
   assert(m.input(SCE_CTRL_CROSS)==quick::Action::none&&m.slot==i);
   m.animate(now+=400000);
   if(!i){std::printf("DRAW load-%u\n",lang);record=true;m.draw();record=false;std::puts("END_DRAW");}
   // Cancel is selected first, with no load request.
   assert(m.input(SCE_CTRL_CROSS)==quick::Action::none&&m.slot==i);
   assert(m.input(SCE_CTRL_CROSS)==quick::Action::none);m.animate(now+=400000);
   if(i&1){m.input(SCE_CTRL_UP);assert(m.input(SCE_CTRL_CROSS)==quick::Action::load&&m.slot==i);}
   else {assert(m.touch(touch(261,false))==quick::Action::none&&m.slot==i);assert(m.touch(touch(261,true))==quick::Action::load&&m.slot==i);}
   m.manual_load_completed();assert(m.open);m.animate(now+=400000);
   assert(m.input(SCE_CTRL_CROSS)==quick::Action::none&&!m.open);
   m.animate(now+=400000);
  }
  m.open_page(quick::Page::load);m.animate(now+=400000);m.input(SCE_CTRL_UP);assert(m.slot<5);
  m.touch(touch(465,false));m.touch(touch(465,true));assert(!m.settings.confirm_before_loading&&m.dirty&&m.slot<5);
  m.input(SCE_CTRL_UP);assert(m.input(SCE_CTRL_CROSS)==quick::Action::load&&m.slot==4);
  // The manual preference does not disable quick-load's existing dialog.
  m.confirm_quick_load();m.animate(now+=400000);assert(m.input(SCE_CTRL_CROSS)==quick::Action::none);
  m.confirm_quick_load();m.input(SCE_CTRL_UP);assert(m.input(SCE_CTRL_CROSS)==quick::Action::quick_load);
  m.show_resume();assert(m.input(SCE_CTRL_CROSS)==quick::Action::resume);
  persistence::Job job;job.write_settings=true;job.settings=m.settings;job.run();assert(job.settings_saved);
  quick::Settings restored;assert(persistence::load_settings(restored)&&!restored.confirm_before_loading);
  restored.confirm_before_loading=255;assert(!restored.valid());assert(restored.repair_touch()&&restored.confirm_before_loading==1);
  m.shutdown();
 }
 puts("PASS: five manual slots x eight languages; Cancel default; touch retains selected slot; safe home after load; toggle/persistence/migration; quick-load and resume unchanged");
}
