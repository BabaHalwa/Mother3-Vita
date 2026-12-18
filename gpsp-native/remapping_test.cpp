// SPDX-License-Identifier: GPL-2.0-only
// Link with quick_menu.cpp and the host Vita2D test stubs.
#include "quick_menu.h"
#include <cassert>
#include <cstdio>

int main() {
    quick::Menu menu;
    assert(menu.init());
    menu.settings.motion=2;
    std::uint64_t now=1000000;
    const auto tick=[&] { now+=300000; menu.animate(now); };
    tick(); menu.toggle(); tick();
    for (int i=0;i<4;++i) menu.input(SCE_CTRL_DOWN);
    menu.input(SCE_CTRL_CROSS); tick(); // Controls
    menu.input(SCE_CTRL_CROSS); tick(); // Mappings
    const auto tap=[&](float y) {
        front::TouchEvent e;
        e.point={700,y}; e.pressed=e.held=true;
        menu.touch(e);
        e.pressed=e.held=false; e.released=e.tap=true;
        menu.touch(e); tick();
    };
    const auto begin=[&](unsigned action) { tap(88+32*action+15); };
    const auto choose=[&](unsigned key) {
        assert(menu.capture_buttons(0));
        assert(menu.capture_buttons(quick::physical[key]));
        tick();
    };
    const auto accept=[&] {
        menu.input(SCE_CTRL_UP); menu.input(SCE_CTRL_CROSS); tick();
    };
    // Left/right no longer cycles or swaps assignments.
    menu.input(SCE_CTRL_RIGHT);
    assert(menu.settings.mapping==quick::Settings{}.mapping);
    menu.input(SCE_CTRL_CROSS); tick();
    for (int i=0;i<10;++i) assert(menu.capture_buttons(SCE_CTRL_CROSS));
    assert(menu.settings.mapping[0]==0);
    choose(1); // Circle must be assignable, not reserved as capture cancellation.
    assert(menu.settings.mapping[0]==0);
    menu.input(SCE_CTRL_CIRCLE); tick(); // Reject conflict, nothing changes.
    assert(menu.settings.mapping[0]==0 && menu.settings.mapping[1]==1);
    begin(0); choose(1); accept();
    assert(menu.settings.mapping[0]==1 && menu.settings.mapping[1]==1);
    assert(menu.shared_actions(0)==(1u<<1));
    begin(2); choose(1); accept(); // Three actions share one button.
    assert(menu.shared_actions(0)==((1u<<1)|(1u<<2)));
    assert(menu.settings.mapping[2]==1 && menu.settings.valid());
    begin(1); choose(0); // Cross is free: commits directly.
    assert(menu.settings.mapping[1]==0 && menu.shared_actions(1)==0);
    assert(menu.shared_actions(0)==(1u<<2));
    begin(0); choose(10); accept(); // Gameplay + display shortcut conflict.
    assert(menu.settings.mapping[0]==10 && menu.settings.mapping[10]==10);
    assert(menu.shared_actions(0)==(1u<<10));
    assert(menu.shared_actions(2)==0);
    menu.draw();
    const auto before=menu.settings.mapping;
    begin(3);
    assert(menu.capture_buttons(0));
    assert(menu.capture_buttons(SCE_CTRL_CROSS|SCE_CTRL_CIRCLE));
    assert(menu.capture_buttons(SCE_CTRL_CROSS)); // Still gated after ambiguity.
    assert(menu.settings.mapping==before);
    tap(243-207.f/2+158); // Touch Cancel, unchanged.
    assert(menu.settings.mapping==before);
    begin(3); menu.toggle(); tick(); menu.toggle(); tick();
    assert(!menu.capture_buttons(SCE_CTRL_CROSS)); // Closing cancels capture.
    assert(menu.settings.mapping==before);
    begin(3); choose(4); tick();
    tap(243-207.f/2+158); // Touch conflict Cancel.
    assert(menu.settings.mapping==before);
    begin(3); choose(4); tick();
    tap(243-207.f/2+110); // Touch Assign anyway.
    assert(menu.settings.mapping[3]==4 && menu.settings.mapping[4]==4);
    // Standalone START and SELECT are deliberately captured from raw input.
    begin(3); choose(2);
    assert(menu.settings.mapping[3]==2);
    begin(3); choose(3);
    assert(menu.settings.mapping[3]==3);
    // Fixed menu chord remains independent of conflicting gameplay mappings.
    quick::ChordInput chord;
    bool toggle=false;
    assert(chord.update(quick::chord,toggle)==0 && toggle);
    assert(chord.update(quick::chord,toggle)==0 && !toggle);
    assert(chord.update(0,toggle)==0 && !toggle);
    menu.input(SCE_CTRL_CIRCLE); tick(); // Controls
    for (int i=0;i<4;++i) menu.input(SCE_CTRL_DOWN);
    menu.input(SCE_CTRL_CROSS); tick(); // Restore controls
    assert(menu.settings.mapping==quick::Settings{}.mapping);
    menu.settings.mapping[0]=12;
    assert(!menu.settings.valid());
    menu.shutdown();
    puts("Capture release gate, cancellation, shared mappings, touch confirmation, chord and restore passed");
}
