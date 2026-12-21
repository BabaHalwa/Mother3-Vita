// SPDX-License-Identifier: GPL-2.0-only
#include "widescreen.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
extern "C" {
std::uint8_t ewram[0x40000]{},iwram[0x10000]{},vram[0x18000]{};
std::uint16_t palette_ram_converted[512]{},io_registers[128]{},oam_ram[512]{};
std::uint32_t reg[64]{};
void gpsp_wide_text(unsigned,int,unsigned,unsigned,std::uint8_t*);
bool gpsp_wide_party_hud_object(unsigned,unsigned);
}
void setup(unsigned entry=0xd2c1){
 std::fill_n(ewram,sizeof ewram,0);std::fill_n(vram,sizeof vram,0x11);std::fill_n(io_registers,128,0);
 ewram[0x4848]=3;ewram[0x195e2]=0x82;io_registers[0]=0x1f00;io_registers[4]=0x0c08;
 for(unsigned i=0;i<1024;++i){vram[0x6000+2*i]=entry;vram[0x6001+2*i]=entry>>8;}
 m3wide::select_profile(1);
}
auto sample(unsigned bg,int x){std::array<std::uint8_t,22> p;gpsp_wide_text(bg,x,150,p.size(),p.data());return p;}
int main(){
 setup();for(int x:{-22,240}){const auto p=sample(0,x);assert(std::all_of(p.begin(),p.end(),[](auto c){return c==0;}));}
 assert(sample(0,0)[0]==0xd1); // Native samples and animation phase stay intact.
 for(unsigned phase=0;phase<256;++phase){io_registers[9]=phase;m3wide::reset_after_state();assert(sample(0,-22)[0]==0&&sample(0,240)[0]==0);}
 for(unsigned entry:{0xc2c1,0xd2bf,0xd380}){setup(entry);assert(sample(0,-22)[0]!=0);}
 setup();ewram[0x195e2]=0x80;assert(sample(0,-22)[0]==0xd1);
 setup();ewram[0x195e2]=0x80;vram[0x6000]=0xc0;vram[0x6001]=0xd2;
 assert(sample(0,-22)[0]==0);assert(gpsp_wide_party_hud_object(0x83,0xf2d3)); // Closing DMA not yet reflected in flags.
 setup();ewram[0x4848]=8;assert(sample(0,-22)[0]==0xd1);
 setup();m3wide::select_profile(0);assert(sample(0,-22)[0]==0xd1);
 setup();io_registers[5]=0x0c08;assert(sample(1,-22)[0]==0xd1); // Other BG layers survive.
 setup();assert(gpsp_wide_party_hud_object(0x83,0xf2d3));assert(gpsp_wide_party_hud_object(0x96,0xe260));
 assert(!gpsp_wide_party_hud_object(0x83,0x0c70));assert(!gpsp_wide_party_hud_object(0x83,0xf300));
 assert(!gpsp_wide_party_hud_object(0x2083,0xf2d3));ewram[0x195e2]=0;assert(!gpsp_wide_party_hud_object(0x83,0xf2d3));
 puts("Party HUD: BG0 tile/palette/state bounds, 256 animation phases, native samples, other BGs and OBJ banks passed");
}
