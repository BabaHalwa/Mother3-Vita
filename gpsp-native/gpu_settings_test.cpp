// SPDX-License-Identifier: GPL-2.0-only
#include "persistence.h"
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <cstddef>
#include <zlib.h>
struct Header{unsigned magic,version,size,checksum;};
static void legacy(const quick::Settings& s,unsigned bytes){
 const Header h{0x43334d56,1,bytes,unsigned(crc32(0,reinterpret_cast<const Bytef*>(&s),bytes))};
 auto*f=std::fopen("ux0:data/mother3/settings.dat","wb");assert(f);assert(std::fwrite(&h,sizeof h,1,f)&&std::fwrite(&s,bytes,1,f));std::fclose(f);
}
int main(){
 std::filesystem::create_directories("ux0:data/mother3");
 const unsigned prefixes[]{offsetof(quick::Settings,menu_style),offsetof(quick::Settings,startup_intro),
  offsetof(quick::Settings,shader),offsetof(quick::Settings,touchscreen),offsetof(quick::Settings,fast_speed),
  offsetof(quick::Settings,fast_frameskip),offsetof(quick::Settings,auto_resume),offsetof(quick::Settings,auto_interval),
  offsetof(quick::Settings,auto_notifications),offsetof(quick::Settings,gpu_boost),sizeof(quick::Settings)};
 for(auto bytes:prefixes){
  quick::Settings old;old.volume=37;old.enhanced=0;old.mapping[0]=old.mapping[1]=10;old.shader=4;
  legacy(old,bytes);quick::Settings loaded;assert(persistence::load_settings(loaded));
  assert(loaded.valid()&&loaded.gpu_boost==0&&loaded.volume==37&&!loaded.enhanced&&loaded.mapping[0]==10&&loaded.mapping[1]==10);
  assert(loaded.shader==(bytes>offsetof(quick::Settings,shader)?4:0));
 }
 for(unsigned shader=5;shader<=7;++shader)for(auto bytes:{unsigned(offsetof(quick::Settings,touchscreen)),unsigned(offsetof(quick::Settings,gpu_boost)),unsigned(sizeof(quick::Settings))}){
  quick::Settings old;old.shader=shader;old.volume=41;old.fullscreen=0;legacy(old,bytes);
  quick::Settings loaded;bool repaired=false;assert(persistence::load_settings(loaded,&repaired));
  assert(repaired&&loaded.valid()&&loaded.shader==0&&loaded.volume==41&&!loaded.fullscreen);
 }
 for(unsigned policy=0;policy<3;++policy){
  persistence::Job job;job.write_settings=true;job.settings.gpu_boost=policy;job.settings.shader=1;job.run();assert(job.settings_saved);
  quick::Settings loaded;assert(persistence::load_settings(loaded)&&loaded.gpu_boost==policy&&loaded.shader==1);
 }
 puts("Legacy v1.10-v2.1.1 prefixes, removed shader migration, duplicate mappings and all GPU policies persisted correctly");
}
