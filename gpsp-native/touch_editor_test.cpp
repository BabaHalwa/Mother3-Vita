// SPDX-License-Identifier: GPL-2.0-only
#include "quick_menu.h"
#include <cassert>
#include <cstdio>
int main() {
    quick::Menu menu;
    assert(menu.init());
    menu.settings.motion=2;
    std::uint64_t now=1000000;
    const auto tick=[&] {now+=300000;menu.animate(now);menu.draw();};
    const auto tap=[&](float x,float y) {
        front::TouchEvent e; e.point={x,y};e.pressed=e.held=true;
        menu.touch(e); e.pressed=e.held=false;e.released=e.tap=true;
        const auto action=menu.touch(e);tick();return action;
    };
    tick(); menu.toggle();tick();
    for(int i=0;i<6;++i)menu.input(SCE_CTRL_DOWN);
    menu.input(SCE_CTRL_CROSS);tick(); // System
    for(int i=0;i<9;++i)menu.input(SCE_CTRL_DOWN);
    assert(menu.settings.auto_interval==5);
    for(unsigned expected:{6u,6u}) {
        menu.input(SCE_CTRL_RIGHT);tick();assert(menu.settings.auto_interval==expected);
    }
    for(unsigned expected:{5u,4u,3u,2u,1u,0u,0u}) {
        menu.input(SCE_CTRL_LEFT);tick();assert(menu.settings.auto_interval==expected);
    }
    front::TouchEvent drag;
    drag.point={783,88+9*32.f+25};drag.pressed=drag.held=true;
    menu.touch(drag); drag.pressed=false;drag.point.x=894;menu.touch(drag);
    assert(menu.settings.auto_interval==6);
    drag.point.x=783;menu.touch(drag);assert(menu.settings.auto_interval==0);
    drag.held=false;drag.released=true;menu.touch(drag);
    menu.input(SCE_CTRL_UP);menu.input(SCE_CTRL_LEFT); // Ask -> Off
    assert(!menu.settings.auto_resume);
    menu.input(SCE_CTRL_DOWN);menu.input(SCE_CTRL_RIGHT);
    assert(menu.settings.auto_interval==0);
    drag.released=false;drag.pressed=drag.held=true;drag.point.x=894;
    menu.touch(drag);drag.pressed=false;menu.touch(drag);
    assert(menu.settings.auto_interval==0); // Disabled touch slider.
    menu.input(SCE_CTRL_DOWN); // Notifications, disabled with Auto-resume Off.
    menu.input(SCE_CTRL_CROSS); assert(menu.settings.auto_notifications==1);
    menu.input(SCE_CTRL_UP);menu.input(SCE_CTRL_UP);menu.input(SCE_CTRL_RIGHT);
    menu.input(SCE_CTRL_DOWN);menu.input(SCE_CTRL_DOWN);
    menu.input(SCE_CTRL_CROSS);assert(!menu.settings.auto_notifications);
    menu.input(SCE_CTRL_CROSS);assert(menu.settings.auto_notifications);
    menu.input(SCE_CTRL_CIRCLE);tick();
    menu.input(SCE_CTRL_DOWN); // Home row0 ->1, choose Controls via touch instead.
    tap(700,88+4*43+20);tick();
    tap(700,88+6*47+20);tick(); // Dedicated editor
    assert(menu.editor_blend()==1);
    for(unsigned layout=0;layout<5;++layout) {
        tap(700+(layout%2)*150,120+(layout/2)*84);
        assert(menu.settings.touch.layout==layout);
        for(unsigned z=0;z<front::zone_count(layout);++z) {
            const auto r=front::zone_rect(layout,z);
            tap(24+600*(r.x+r.w*.5f),96+340*(r.y+r.h*.5f));
            tap(700,370); // Single tap
            tap(65+5*85,469); // Screen scale icon
            assert(menu.settings.touch.bindings[layout][z].single==front::Shortcut::scale);
            tap(850,370); // Double tap
            tap(65+6*85,511); // FPS icon
            assert(menu.settings.touch.bindings[layout][z].dual==front::Shortcut::fps);
        }
    }
    const auto before=menu.settings;
    tap(860,290); // Test mode
    menu.touch({});menu.take_sound(); // Release gate before the demonstration.
    front::TouchEvent e;e.point={50,120};e.contacts=1;e.finger=12;
    menu.touch(e);now+=20000;menu.animate(now);
    e.contacts=0;menu.touch(e);now+=100000;menu.animate(now);
    e.contacts=1;e.finger=13;menu.touch(e); // Demonstrate double, never execute.
    assert(menu.take_sound()==quick::Sound::confirm);
    assert(menu.settings.fullscreen==before.fullscreen && menu.settings.fps==before.fps && menu.open);
    menu.input(SCE_CTRL_SQUARE);tick(); // Stop test
    tap(700,420);assert(!menu.settings.touch_shortcuts && menu.settings.touchscreen);
    tap(700,420);assert(menu.settings.touch_shortcuts);
    menu.input(SCE_CTRL_CIRCLE);tick(); // Controls
    assert(menu.editor_blend()==0);
    menu.settings.touchscreen=0;
    assert(menu.settings.touch_shortcuts); // Independent switches.
    menu.confirm_quick_load();tick();
    assert(menu.input(SCE_CTRL_CIRCLE)==quick::Action::none);tick();
    menu.confirm_quick_load();tick();
    menu.input(SCE_CTRL_UP);
    assert(menu.input(SCE_CTRL_CROSS)==quick::Action::quick_load);
    menu.shutdown();
    puts("Graphical editor, all layouts/bindings, test mode, interval slider/disable and quick-load confirmation passed");
}
