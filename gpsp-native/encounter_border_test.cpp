// SPDX-License-Identifier: GPL-2.0-only
#include "widescreen.h"
#include <cassert>
#include <cstring>
#include <cstdio>
extern "C" {
std::uint8_t ewram[0x40000]{},iwram[0x10000]{},vram[0x18000]{};
std::uint16_t palette_ram_converted[512]{},io_registers[128]{},oam_ram[512]{};
std::uint32_t reg[64]{};
bool gpsp_wide_center_ui();
void gpsp_wide_begin();
}
int main(){
    m3wide::select_profile(1);
 using namespace m3wide;
 // Verified v1.3a entry, and negative tests for stale post-battle mode/type.
 ewram[0x4848]=3;ewram[0x5c00]=8;ewram[0x51e4]=1;ewram[0xb55c]=5;
 auto entry=cinematic_signal();assert(entry.encounter&&!entry.encounter_flash);
 ewram[0x5c00]=9;io_registers[0]=0x1d40;io_registers[40]=0x1e41;
 assert(cinematic_signal().encounter_flash);
 for(unsigned mode=0;mode<16;++mode){ewram[0x5c00]=mode;assert(cinematic_signal().encounter==(mode==8||mode==9));}
 ewram[0x5c00]=9;
 for(unsigned engine=0;engine<15;++engine){ewram[0x4848]=engine;assert(cinematic_signal().encounter==(engine>=2&&engine<=7));}
 ewram[0x4848]=3;ewram[0x47e0]=1;assert(!cinematic_signal().encounter);ewram[0x47e0]=0;
 ewram[0x51e4]=2;assert(!cinematic_signal().encounter);ewram[0x51e4]=1;
 ewram[0xb55c]=0;assert(!cinematic_signal().encounter);ewram[0xb55c]=5;

 // Earliest contact: MODE_ENCOUNTER is published before exit reason 1.
 ewram[0x5c00]=8;ewram[0x51e4]=0;io_registers[0]=0x1c40;
 assert(cinematic_signal().encounter);
 // Capture the first enabled BG0 scanline with NO alpha-blend register.
 // The callback then observes different registers (mixed field/battle frame).
 for(unsigned first:{0u,17u,137u,159u}){
  reset_after_state();io_registers[0]=0x1d40;io_registers[40]=0;
  io_registers[3]=first;gpsp_wide_center_ui();gpsp_wide_scanlines=160;
  ewram[0x4848]=8;ewram[0x5c00]=9;io_registers[0]=0x3f40;
  io_registers[6]=0x1d07;io_registers[7]=0x1c0b;
  auto mixed=cinematic_signal();
  assert(mixed.encounter&&mixed.encounter_flash&&mixed.encounter_scanline==first&&!mixed.battle_background);
  CinematicBorders bars;CinematicSignal field{false,false,false,true,true,false,true};
  bars.update(field,1000000);bars.update(field,1350000);assert(bars.width()==0);
  bars.update(mixed,1366743);assert(bars.width()==22); // No partial opacity, even at y=159.
  gpsp_wide_begin();
  for(unsigned y=0;y<160;++y){io_registers[3]=y;gpsp_wide_center_ui();}
  auto fresh=cinematic_signal();assert(!fresh.encounter&&fresh.battle_background&&fresh.battle_scanlines==160);
  bars.update(fresh,1383486);assert(bars.width()<22&&bars.width()>0); // smooth reopening
  bars.update(fresh,1733486);assert(bars.width()==0);
  // A frame with disabled margins / frameskip cannot replay old observations.
  gpsp_wide_scanlines=0;ewram[0x4848]=3;ewram[0x5c00]=0;ewram[0x51e4]=0;
  assert(!cinematic_signal(false).encounter);
  ewram[0x5c00]=8;
 }
 // An overworld loop entered through return dispatcher 5 can initiate again.
 ewram[0x4848]=5;ewram[0x5c00]=8;ewram[0x51e4]=0;
 assert(cinematic_signal().encounter);
 ewram[0x5c00]=9;ewram[0x51e4]=1;io_registers[6]=0x1d07;io_registers[7]=0x1c0b;
 assert(!cinematic_signal().encounter); // Old battle scanout during return.
 io_registers[6]=0x0e42;io_registers[7]=0x0f43;assert(cinematic_signal().encounter);
 // A real script-requested boss battle has no normal MODE_ENCOUNTER stage.
 ewram[0x4848]=3;ewram[0x47e0]=1;ewram[0x5c00]=1;ewram[0x51e4]=1;ewram[0xf914]=1;
 assert(cinematic_signal().encounter);
 ewram[0x51e4]=0;assert(!cinematic_signal().encounter); // ordinary dialogue/cinematics
 ewram[0x51e4]=1;ewram[0xf914]=0;assert(!cinematic_signal().encounter); // stale return request
 ewram[0x47e0]=0;ewram[0x5c00]=9;ewram[0x51e4]=1;

 // A 60-ms close completes before BG0's five-frame enable point, including
 // fast-forward and skipped render frames. The slide itself stays eased.
 for(unsigned speed=1;speed<=5;++speed){
  CinematicBorders bars;CinematicSignal field{false,false,false,true,true,false,true};
  std::uint64_t now=1000000;bars.update(field,now);bars.update(field,now+=350000);
  auto trigger=field;trigger.exploration=trigger.playable=false;trigger.encounter=true;
  bars.update(trigger,now+=16743/speed,true,true,true,speed);
  assert(bars.width()>0&&bars.width()<22); // Slide, not a first-frame snap.
  for(unsigned i=1;i<4;++i)bars.update(trigger,now+=16743/speed,true,true,i%3==0,speed);
  assert(bars.width()==22);
  for(unsigned i=0;i<120;++i)bars.update(trigger,now+=16743/speed,true,true,i%3==0,speed);
  assert(bars.width()==22); // Stay closed throughout the encounter.
  auto combat=field;combat.battle=combat.battle_background=true;
  bars.update(combat,now+=175000,true,true,true,speed);assert(bars.width()==11);
  bars.update(combat,now+=175000,true,true,true,speed);assert(bars.width()==0);
  bars.update(combat,now+=16743/speed,true,true,true,speed);assert(bars.width()==0);
 }
 for(unsigned speed=1;speed<=5;++speed){
  CinematicBorders bars;CinematicSignal field{false,false,false,true,true,false,true};
  std::uint64_t now=1000000;bars.update(field,now);bars.update(field,now+=350000);assert(bars.width()==0);
  auto cue=field;cue.exploration=false;cue.playable=false;cue.encounter=true;
  for(unsigned i=0;i<30;++i)bars.update(cue,now+=16743/speed,true,true,i%3==0);
  auto flash=cue;flash.encounter_flash=true;
  bars.update(flash,now+=16743/speed,true,true,false);assert(bars.width()==22);
  auto combat=field;combat.battle=true;combat.exploration=false;
  bars.update(combat,now+=16743/speed);assert(bars.width()==22&&bars.prepare_margins());
  combat.battle_background=true;
  bars.update(combat,now+=16743/speed,true,true,false);assert(bars.width()==22); // fresh frame required
  bars.update(combat,now+=350000);assert(bars.width()==0);
  // Changing active battle layouts must never retrigger entry borders.
  combat.battle_background=false;bars.update(combat,now+=16743);assert(bars.width()==0);
  for(unsigned i=0;i<120;++i)bars.update(field,now+=16743);assert(bars.width()==0);
  bars.update(cue,now+=16743,true,false);assert(bars.width()==22); // Motion setting.
  // Original mode ignores the encounter policy, and restoring mid-flash is safe.
  bars.update(flash,now+=350000,false);assert(bars.width()==22);
  CinematicBorders restored;restored.update(flash,now);assert(restored.width()==22);
 }
 std::puts("encounter gate, front/rear-independent framing, 1x-5x, skipped frames, fresh battle reveal and return passed");
}
