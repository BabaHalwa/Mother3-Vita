// SPDX-License-Identifier: GPL-2.0-only
// Host-only private-fixture replay. Arguments: ROM, same-ROM raw state, output JSON.
#include "widescreen.h"
#include <libretro.h>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>
extern "C" {
extern unsigned char ewram[],vram[];
extern unsigned short io_registers[],oam_ram[],palette_ram_converted[];
void gpsp_frontend_skip_frame(int);
unsigned gpsp_wide_clock(){return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
}
namespace {
unsigned tick=0,keys=0,rendered=0,skipped=0,ready=0,battle=0,pause=0,scripted=0,sky=0;
unsigned long long audio_frames=0,nonzero=0;
m3wide::CinematicBorders borders;
m3wide::Presentation renderer;
std::array<std::uint16_t,284*160> canvas;
bool env(unsigned cmd,void* p){
 if(cmd==RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY){*static_cast<const char**>(p)="rom";return true;}
 if(cmd==RETRO_ENVIRONMENT_SET_PIXEL_FORMAT)return true;
 if(cmd!=RETRO_ENVIRONMENT_GET_VARIABLE)return false;
 auto& v=*static_cast<retro_variable*>(p);
 if(!std::strcmp(v.key,"gpsp_bios"))v.value="official";
 else if(!std::strcmp(v.key,"gpsp_boot_mode"))v.value="game";
 else if(!std::strcmp(v.key,"gpsp_frameskip"))v.value="disabled";
 else return false;return true;
}
std::int16_t input(unsigned,unsigned,unsigned,unsigned id){return (keys>>id)&1;}
std::size_t audio(const short* p,std::size_t n){audio_frames+=n;for(unsigned i=0;i<n*2;++i)nonzero+=p[i]!=0;return n;}
void video(const void* p,unsigned,unsigned,std::size_t pitch){
 const auto sig=m3wide::cinematic_signal(p!=nullptr);
 borders.update(sig,(tick+1)*16743ull,true,true,p!=nullptr,tick>=420?5:1);
 ready+=sig.ready;battle+=sig.battle;pause+=sig.pause;scripted+=sig.scripted;
 if(!p){++skipped;return;}++rendered;
 renderer.forced_into(canvas.data(),284,p,pitch,{ewram,vram,palette_ram_converted,io_registers,oam_ram});
 for(unsigned y=0;y<160;++y)assert(!std::memcmp(canvas.data()+284*y+22,static_cast<const char*>(p)+y*pitch,480));
 sky+=m3wide::render_debug().sunflower;
}
}
int main(int argc,char** argv){
 assert(argc==4);m3wide::select_profile(1);
 retro_set_environment(env);retro_set_video_refresh(video);retro_set_audio_sample_batch(audio);retro_set_input_poll([]{});retro_set_input_state(input);retro_init();
 retro_game_info game{argv[1],nullptr,0,nullptr};assert(retro_load_game(&game));
 std::vector<unsigned char> state(retro_serialize_size());
 auto* f=std::fopen(argv[2],"rb");assert(f&&std::fread(state.data(),state.size(),1,f)==1);std::fclose(f);
 assert(retro_unserialize(state.data(),state.size()));m3wide::reset_after_state();
 const unsigned expected_map=ewram[0xc3ac]|(ewram[0xc3ad]<<8);
 std::vector<unsigned char> saved(state.size());
 for(tick=0;tick<600;++tick){
  if(tick==180)assert(retro_serialize(saved.data(),saved.size()));
  if(tick==240){assert(retro_unserialize(saved.data(),saved.size()));m3wide::reset_after_state();borders={};}
  const unsigned directions[]{RETRO_DEVICE_ID_JOYPAD_RIGHT,RETRO_DEVICE_ID_JOYPAD_LEFT,RETRO_DEVICE_ID_JOYPAD_UP,RETRO_DEVICE_ID_JOYPAD_DOWN};
  keys=tick<240?1u<<directions[tick/60]:tick==300?1u<<RETRO_DEVICE_ID_JOYPAD_START:tick>=330&&tick<400&&tick%15==0?1u<<RETRO_DEVICE_ID_JOYPAD_B:0;
  m3wide::gpsp_wide_enabled=m3wide::gpsp_wide_allow_actors=borders.prepare_margins();
  m3wide::set_sky_reveal(1.f-borders.width()/22.f);m3wide::gpsp_wide_scanlines=0;
  gpsp_frontend_skip_frame(tick>=420&&tick%3!=0);retro_run();
 }
 assert(rendered>200&&skipped>50&&ready>0&&nonzero>0);
 f=std::fopen(argv[3],"wb");assert(f);
 std::fprintf(f,"{\"initial_map\":%u,\"rendered\":%u,\"skipped\":%u,\"ready\":%u,\"battle\":%u,\"pause\":%u,\"scripted\":%u,\"sunflower\":%u,\"audio_frames\":%llu,\"nonzero_samples\":%llu,\"native_center_match\":true,\"state_roundtrip\":true}\n",expected_map,rendered,skipped,ready,battle,pause,scripted,sky,audio_frames,nonzero);
 std::fclose(f);retro_unload_game();retro_deinit();return 0;
}
