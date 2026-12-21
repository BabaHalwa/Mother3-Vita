// SPDX-License-Identifier: GPL-2.0-only
#include "widescreen.h"
#include <cassert>
#include <cstdio>
extern "C" {
std::uint8_t ewram[0x40000]{},iwram[0x10000]{},vram[0x18000]{};
std::uint16_t palette_ram_converted[512]{},io_registers[128]{},oam_ram[512]{};
std::uint32_t reg[64]{};
void gpsp_wide_actor(unsigned);
}
int main(){
    m3wide::select_profile(1);
    using namespace m3wide;
    CinematicBorders bars;
    CinematicSignal explore{false,false,false,true,true,false,true};
    std::uint64_t now=1000000;
    bars.update(explore,now);bars.update(explore,now+=350000);assert(bars.width()==0);
    unsigned unintended=0;
    // Render failures, skipped frames, and fluctuating playable signals must
    // not invent a native-aspect policy after gameplay has opened the view.
    for(unsigned i=0;i<10000;++i){
        auto frame=explore;frame.ready=i%7!=0;frame.playable=i%11!=0;frame.render_gap=!frame.ready;
        bars.update(frame,now+=16743,true,true,i%3!=0);
        unintended+=bars.width()!=0;
        assert(bars.prepare_margins() && !bars.closing());
    }
    assert(unintended==0);
    auto unavailable=explore;unavailable.ready=false;
    bars.update(unavailable,now+=175000,false);
    assert(bars.width()==11); // Readiness cannot accelerate a manual close.
    bars.update(explore,now+=175000,true);assert(bars.width()==0);
    auto dialogue=explore;dialogue.scripted=true;dialogue.exploration=false;dialogue.ready=false;
    bars.update(dialogue,now+=16743);assert(bars.width()==0);
    auto cue=dialogue;cue.ready=true;cue.cue=true;
    bars.update(cue,now+=175000);assert(bars.width()==11 && bars.closing());
    cue.cue=false;bars.update(cue,now+=175000);assert(bars.width()==22);
    for(unsigned i=0;i<6;++i)bars.update(explore,now+=16743);
    bars.update(explore,now+=350000);assert(bars.width()==0);
    auto pause=explore;pause.pause=true;pause.ready=false;
    bars.update(pause,now+=175000);assert(bars.width()==11);
    bars.update(pause,now+=175000);assert(bars.width()==22);
    auto waiting=explore;waiting.ready=false;
    bars.update(waiting,now+=350000);assert(bars.width()==22 && bars.prepare_margins());
    bars.update(explore,now+=350000);assert(bars.width()==0);
    bars.update(explore,now+=87500,false);assert(bars.width()>0);
    bars.update(explore,now+=87500,true);assert(bars.width()==0);
    auto combat=explore;combat.battle=true;combat.scripted=combat.cue=true;
    bars.update(combat,now+=350000);assert(bars.width()==0);
    auto native=explore;native.immediate=true;
    bars.update(native,now+=1000);assert(bars.width()==22);
    auto startup=explore;startup.startup=true;
    bars.update(startup,now+=1000);assert(bars.width()==22);
    auto first=explore;first.ready=false;
    bars.update(first,now+=16743,true,true,false);
    assert(bars.width()==22 && bars.prepare_margins()); // No cached logo readiness.
    bars.update(first,now+=350000);assert(bars.width()==22 && bars.prepare_margins());
    bars.update(explore,now+=350000);assert(bars.width()==0);
    // Real signal construction: room/scanline/data gaps are rendering facts.
    ewram[0x4848]=3;io_registers[0]=0xc00;io_registers[6]=0xe00;io_registers[7]=0xf00;
    reset_after_state();gpsp_wide_actor(0x080106cc);
    auto gap=cinematic_signal(false);
    assert(gap.exploration && gap.playable && gap.render_gap && !gap.immediate && !gap.cue);
    bars.update(gap,now+=16743);assert(bars.width()==0 && bars.prepare_margins());
    ewram[0x5c00]=7;assert(cinematic_signal().immediate); // Actual room transition.
    ewram[0x5c00]=1;gpsp_wide_actor(0x08020790);
    const auto film=cinematic_signal();assert(film.cue && film.immediate);
    std::printf("10000 readiness/frameskip fluctuations: %u unintended transitions; scene policies passed\n",unintended);
}
