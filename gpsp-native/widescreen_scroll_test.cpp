// SPDX-License-Identifier: GPL-2.0-only
// Host: c++ -O2 -std=c++17 gpsp-native/widescreen_scroll_test.cpp
//       gpsp-native/widescreen.cpp -o /tmp/wide-scroll-test
#include "widescreen.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
extern "C" {
std::uint8_t ewram[0x40000]{}, iwram[0x10000]{}, vram[0x18000]{};
std::uint16_t palette_ram_converted[512]{}, io_registers[128]{}, oam_ram[512]{};
std::uint32_t reg[64]{};
void gpsp_wide_begin();
void gpsp_wide_text(unsigned, int, unsigned, unsigned, std::uint8_t*);
}
static void put(std::uint8_t* p, unsigned v) { p[0]=v; p[1]=v>>8; }
static unsigned palette(unsigned column) { return 1 + column % 7; }
static void setup(unsigned phase) {
    std::fill_n(ewram, sizeof ewram, 0);
    std::fill_n(vram, sizeof vram, 0);
    std::fill_n(io_registers, 128, 0);
    ewram[0x4848]=3; ewram[0x5c11]=32; // Overworld; map-wide horizontal wrap.
    put(ewram+0xc3ac,0x44);
    put(ewram+0x9c88,0x8000); put(ewram+0x9c8a,0x0201);
    ewram[0x1800a]=15;
    std::fill_n(ewram+0x1800c,4,1);
    std::fill_n(vram+32,32,0x11);
    io_registers[0]=0x1e40;
    for(unsigned bg=1;bg<=3;++bg) {
        const unsigned cells=0x10000+0x2000*(bg-1);
        put(ewram+0x5c5c+4*(bg-1),cells&65535);
        put(ewram + 0x5c5e + 4*(bg-1),0x0200+(cells>>16));
        ewram[0x5c1c+4*(bg-1)]=10; // 48x32 metatiles.
        ewram[0xb4e5+0x38*(bg-1)]=bg==3?3:1;
        put(ewram+0xb4b8+0x38*(bg-1),phase);
        put(ewram+0xb4ba+0x38*(bg-1),phase);
        io_registers[4+bg]=(12+bg)*256;
        io_registers[8+2*bg]=phase+(bg==3?64:0);
        io_registers[9+2*bg]=phase;
        for(unsigned y=0;y<32;++y)for(unsigned x=0;x<48;++x)
            put(ewram+cells+2*(y*48+x),1 | ((bg==3 && x>=16 ? 8:palette(x))<<10));
        for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x)
            put(vram+(12+bg)*2048+2*(y*32+x),1|(palette(x/2)<<12));
    }
    m3wide::reset_after_state();
}
static std::array<std::uint8_t,22> strip(unsigned bg,int x) {
    std::array<std::uint8_t,22> result{};
    gpsp_wide_text(bg,x,0,22,result.data());
    return result;
}
static bool ready() {
    for(unsigned bg=1;bg<=3;++bg) strip(bg,-22);
    m3wide::gpsp_wide_scanlines=160;
    return m3wide::cinematic_signal().ready;
}
int main() {
    m3wide::select_profile(1);
    for(unsigned phase=0;phase<16;++phase) {
        setup(phase);
        for(int start : {-22,240}) {
            const auto field=strip(1,start), sky=strip(3,start);
            for(unsigned i=0;i<22;++i) {
                const int x=start+int(i)+int(phase);
                const unsigned world=(x+768)%768, repeated=(x+64+256)%256;
                assert(field[i]==1+16*palette(world/16));
                assert(sky[i]==1+16*palette(repeated/16));
            }
        }
        assert(ready());
    }
    setup(0);
    // One bad interior tile must reject the whole layer, even if the other
    // layers and most of this layer agree. No "any accepted layer" reveal.
    put(vram+15*2048+2*17,0x8001);
    assert(!ready());
    const auto rejected=strip(3,240);
    assert(std::all_of(rejected.begin(),rejected.end(),[](auto v){return v==0;}));
    setup(0); put(ewram+0x5c66,0xffff);
    assert(!ready());
    // A streamer updates coarse/fine metadata during scanout, before it
    // clears dirty. Continue a proven world origin and read CURRENT texels.
    setup(0);
    std::fill_n(ewram+0x10000,48*32*2,0);
    std::fill_n(vram+13*2048,2048,0);
    put(ewram+0x10000+2*16,1|(5<<10)); // Scenery outside native X=240.
    auto before=strip(1,240);assert(before[16]==81);
    put(ewram+0xb4b0,65535);put(ewram+0xb4b8,15);
    put(ewram+0x18cba,1);
    std::fill_n(vram+32,32,0x22);
    std::array<std::uint8_t,22> live{};
    gpsp_wide_text(1,240,1,22,live.data());
    assert(live[16]==82); // New palette index: no retained old margin pixels.
    assert(ready() && (m3wide::render_debug().empty_pending&2));
    // Proofs never cross frames or permit a changed/untrusted source.
    gpsp_wide_begin();assert(!ready());
    put(ewram+0x18cba,0);gpsp_wide_begin();assert(ready());
    put(ewram+0x5c5e,0xffff);gpsp_wide_begin();assert(!ready());
    puts("Map wrap, independent coarse scroll/256px repeat, 16 fine phases, all-layer validation and bounds passed");
    puts("Pending empty foreground: same-frame coordinate proof, fresh pixels, frame/source invalidation passed");
}
