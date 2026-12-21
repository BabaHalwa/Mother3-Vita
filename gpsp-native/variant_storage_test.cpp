// SPDX-License-Identifier: GPL-2.0-only
// Run in an empty temporary working directory with the POSIX Vita I/O adapter.
#include "persistence.h"
#include "rom_variants.h"
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <cstring>
#include <zlib.h>
int main(){
 using namespace persistence;
 std::filesystem::create_directories("ux0:data/mother3");
 for(unsigned i=0;i<16;++i){
  const auto& v=roms::variants[i];const auto root=std::string(roms::progress_root(v));
  assert((i==0)==(root=="ux0:data/mother3"));
  std::filesystem::create_directories(root);select_rom(v.crc,root.c_str());
  Job save;save.action=quick::Action::save;save.state.assign(425984,static_cast<unsigned char>(i+1));save.battery.fill(i);
  // Changing the global selection cannot redirect an already captured worker job.
  select_rom(roms::variants[(i+1)%16].crc,"ux0:data/mother3/not-the-owner");
  for(unsigned slot=0;slot<5;++slot){save.slot=slot;save.run();assert(save.success);}
  save.quick=true;save.run();assert(save.success);save.quick=false;save.automatic=true;save.run();assert(save.success);
  for(unsigned other=0;other<16;++other){
   Job load;load.state_root=save.state_root;load.rom_identity=roms::variants[other].crc;load.battery=save.battery;load.state.resize(save.state.size());load.action=quick::Action::load;
   for(unsigned slot=0;slot<5;++slot){load.slot=slot;load.run();assert(load.success==(other==i));if(load.success)assert(load.state==save.state);}
   load.quick=true;load.run();assert(load.success==(other==i));load.quick=false;load.automatic=true;load.run();assert(load.success==(other==i));
  }
 }
 select_rom(roms::variants[0].crc,"ux0:data/mother3");
 // Existing settings prefixes migrate without losing shared preferences.
 const unsigned lengths[]{offsetof(quick::Settings,menu_style),offsetof(quick::Settings,startup_intro),offsetof(quick::Settings,shader),offsetof(quick::Settings,touchscreen),offsetof(quick::Settings,fast_speed),offsetof(quick::Settings,fast_frameskip),offsetof(quick::Settings,auto_resume),offsetof(quick::Settings,auto_interval),offsetof(quick::Settings,auto_notifications),offsetof(quick::Settings,gpu_boost),offsetof(quick::Settings,language),sizeof(quick::Settings)};
 for(unsigned n:lengths){
  quick::Settings original;original.volume=45;original.mapping[0]=original.mapping[1]=10;
  struct Header{unsigned magic,version,size,checksum;}h{0x43334d56,1,n,static_cast<unsigned>(crc32(0,reinterpret_cast<const Bytef*>(&original),n))};
  auto* f=std::fopen("ux0:data/mother3/settings.dat","wb");assert(f);std::fwrite(&h,sizeof h,1,f);std::fwrite(&original,n,1,f);std::fclose(f);
  quick::Settings restored;assert(load_settings(restored)&&restored.valid()&&restored.volume==45&&restored.mapping==original.mapping&&restored.language==0);
 }
 for(unsigned language=0;language<=8;++language){Job job;job.write_settings=true;job.settings.language=language;job.run();assert(job.settings_saved);quick::Settings result;assert(load_settings(result)&&result.language==language);}
 puts("16 variant paths; 1792 manual/quick/auto identity checks; immutable worker identity; legacy settings and 9 language preferences passed");
}
