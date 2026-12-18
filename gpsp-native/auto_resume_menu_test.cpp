// SPDX-License-Identifier: GPL-2.0-only
#include "quick_menu.h"
#include <cassert>
#include <cstdio>

int main() {
    quick::Menu menu;
    assert(menu.init());
    std::uint64_t now=1000000;
    const auto tick=[&](unsigned us=200000) { now+=us; menu.animate(now); menu.draw(); };
    tick(); menu.show_resume(); tick(1);
    assert(menu.showing_resume());
    tick();
    assert(menu.input(SCE_CTRL_CROSS)==quick::Action::resume);
    tick(1); assert(menu.showing_resume()); // Animated dismissal, not an abrupt cut.
    tick(); assert(!menu.showing_resume());
    menu.show_resume(); tick(); tick();
    menu.input(SCE_CTRL_DOWN);
    assert(menu.input(SCE_CTRL_CROSS)==quick::Action::start_normally);
    tick(); tick();
    menu.show_resume(); tick(); tick();
    front::TouchEvent event;
    event.released=event.tap=true; event.point={480,390};
    assert(menu.touch(event)==quick::Action::start_normally);
    tick(); tick();
    menu.show_resume(); tick(); tick();
    event.point={480,345};
    assert(menu.touch(event)==quick::Action::resume);
    tick(); tick();
    menu.show_resume(); tick(); tick();
    assert(menu.input(SCE_CTRL_CIRCLE)==quick::Action::start_normally);
    tick(); tick();
    menu.settings.motion=2;
    menu.toggle(); tick();
    for (int i=0;i<6;++i) menu.input(SCE_CTRL_DOWN);
    menu.input(SCE_CTRL_CROSS); tick();
    for (int i=0;i<8;++i) menu.input(SCE_CTRL_DOWN);
    assert(menu.settings.auto_resume==1);
    for (unsigned expected:{2u,0u,1u}) {
        menu.input(SCE_CTRL_CROSS); tick();
        assert(menu.settings.auto_resume==expected && menu.settings.valid());
    }
    menu.shutdown();
    puts("Resume dialog animation, physical/touch choices, cancellation and System modes passed");
}
