// SPDX-License-Identifier: GPL-2.0-only
// Host: c++ -O2 -std=c++17 gpsp-native/sunflower_sky_test.cpp
//       gpsp-native/widescreen.cpp -o /tmp/sunflower-sky-test
#include "widescreen.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
extern "C" {
std::uint8_t ewram[0x40000]{}, iwram[0x10000]{}, vram[0x18000]{};
std::uint16_t palette_ram_converted[512]{}, io_registers[128]{}, oam_ram[512]{};
std::uint32_t reg[64]{};
void gpsp_wide_text(unsigned,int,unsigned,unsigned,std::uint8_t*);
void gpsp_wide_actor(unsigned);
}
static void put(unsigned p,unsigned v){ewram[p]=v;ewram[p+1]=v>>8;}
static unsigned original(unsigned x,unsigned y){
    x=(x+io_registers[14])&255; y=(y+io_registers[15])&255;
    const unsigned a=0x7800+2*((y/8)*32+x/8), entry=vram[a]+256*vram[a+1];
    const unsigned pixel=(x&7)^((entry&0x400)?7:0), row=(y&7)^((entry&0x800)?7:0);
    const auto byte=vram[(entry&1023)*32+row*4+pixel/2];
    const unsigned color=(byte>>(4*(pixel&1)))&15;
    return color?(entry>>12)*16+color:0;
}
int main(){
    m3wide::select_profile(1);
    using namespace m3wide;
    put(0xc3ac,0x44);ewram[0x4848]=3;
    io_registers[0]=0x1e40;io_registers[6]=0x0e42;io_registers[7]=0x0f43;
    put(0x5c24,0x084a);ewram[0xb555]=3;
    put(0x5c64,0x1000);put(0x5c66,0x0200);
    put(0x9c88,0x4000);put(0x9c8a,0x0200);
    put(0x1000,0x09c5);put(0x1000+2*22*48,0x0a00);put(0x1020,0x0300);
    for(unsigned i=0;i<1024;++i){
        const unsigned entry=(1+(i&3))|((i&3)<<10)|((i&15)<<12);
        vram[0x7800+i*2]=entry;vram[0x7801+i*2]=entry>>8;
    }
    for(unsigned i=32;i<160;++i)vram[i]=i*13;
    assert(!gpsp_wide_sky(3));
    for(float reveal:{.125f,.5f,.875f,1.f}){
        set_sky_reveal(reveal);assert(gpsp_wide_sky(3));assert(!gpsp_wide_sky(2));
        const int extra=int(reveal*256+.5f)*44, span=240*256+extra;
        unsigned last=0;
        for(int x=-22;x<262;++x){
            const unsigned expected=std::max(0,std::min(239,((x*256+extra/2+128)*240)/span));
            assert(gpsp_wide_sky_x(x)==expected && expected>=last);last=expected;
        }
        for(unsigned phase:{0u,1u,7u,8u,15u,16u,255u,256u,511u,65535u}){
            io_registers[14]=phase;io_registers[15]=phase;
            for(unsigned y:{0u,7u,15u,80u,159u})for(int x=-22;x<262;++x){
                std::uint8_t color=0;gpsp_wide_text(3,x,y,1,&color);
                assert(color==original(gpsp_wide_sky_x(x),y));
            }
        }
    }
    assert(gpsp_wide_sky_x(-22)==0 && gpsp_wide_sky_x(261)==239);
    put(0xc3ac,0x45);assert(!gpsp_wide_sky(3));put(0xc3ac,0x44);
    io_registers[7]^=0x4000;assert(!gpsp_wide_sky(3));io_registers[7]^=0x4000;
    io_registers[0]|=128;assert(!gpsp_wide_sky(3));io_registers[0]&=~128;
    io_registers[0]^=0x800;assert(!gpsp_wide_sky(3));io_registers[0]^=0x800;
    ewram[0x4848]=9;assert(!gpsp_wide_sky(3));ewram[0x4848]=3;
    put(0x5c24,0x084b);assert(!gpsp_wide_sky(3));put(0x5c24,0x084a);
    put(0x1000,0);assert(!gpsp_wide_sky(3));put(0x1000,0x09c5);
    put(0x5c66,0xffff);assert(!gpsp_wide_sky(3));put(0x5c66,0x0200);
    ewram[0xb555]=1;assert(!gpsp_wide_sky(3));ewram[0xb555]=3;
    gpsp_wide_enabled=0;assert(!gpsp_wide_sky(3));gpsp_wide_enabled=1;
    reset_after_state();assert(!gpsp_wide_sky(3));
    set_sky_reveal(1);assert(gpsp_wide_sky(3));
    set_sky_reveal(0);assert(!gpsp_wide_sky(3));
    set_sky_reveal(1);put(0xc3ac,0x45);set_sky_reveal(1);
    put(0xc3ac,0x44);assert(!gpsp_wide_sky(3)); // Inactive scene clears expansion state.
    ewram[0x5c00]=1;gpsp_wide_actor(0x0801e8fc);
    render_debug();render_debug(); // Diagnostics must not consume cinematic cues.
    assert(cinematic_signal().cue);
    puts("Sunflower gate, animated mapping, negative X, 9-bit scroll wrap, flips, palette, transparency and state reset passed");
}
