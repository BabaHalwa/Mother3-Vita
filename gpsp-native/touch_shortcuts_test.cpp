// SPDX-License-Identifier: GPL-2.0-only
#include "touch_shortcuts.h"
#include "auto_resume.h"
#include <cassert>
#include <cstdio>
using namespace front;
int main() {
    TouchConfig config;
    assert(config.valid() && config.bindings[0][0].dual==Shortcut::fast_forward &&
           config.bindings[0][1].dual==Shortcut::menu);
    for (unsigned layout=0;layout<5;++layout) {
        config.layout=layout;
        for (unsigned z=0;z<zone_count(layout);++z) {
            const auto r=zone_rect(layout,z);
            Point near{(r.x+r.w*.15f)*960,(r.y+r.h*.15f)*544};
            Point far{(r.x+r.w*.85f)*960,(r.y+r.h*.85f)*544};
            assert(touch_zone(layout,near)==int(z) && touch_zone(layout,far)==int(z));
            config.bindings[layout][z]={Shortcut::fps,Shortcut::menu};
            ZoneGestures t;
            assert(t.update(config,1,1,near,1000).action==Shortcut::none);
            assert(t.update(config,1,1,far,30000).action==Shortcut::none); // Forgiving swipe.
            assert(t.update(config,0,0,{},50000).action==Shortcut::none); // Wait for double.
            auto hit=t.update(config,1,2,far,300000);
            assert(hit.action==Shortcut::menu && hit.zone==z && hit.dual);
            for(int i=0;i<5;++i) assert(t.update(config,1,2,near,310000+i*1000).action==Shortcut::none);
            assert(t.update(config,0,0,{},350000).action==Shortcut::none);
            t.reset(); t.update(config,0,0,{},0);
            t.update(config,1,1,near,1000); t.update(config,0,0,{},2000);
            hit=t.update(config,0,0,{},402001);
            assert(hit.action==Shortcut::fps && !hit.dual);
            assert(t.update(config,0,0,{},500000).action==Shortcut::none);
            config.bindings[layout][z]={Shortcut::shader,Shortcut::none};
            t.reset(); t.update(config,0,0,{},0);
            t.update(config,1,1,near,1000);
            assert(t.update(config,0,0,{},2000).action==Shortcut::shader); // Immediate single.
            t.update(config,1,1,near,5000); t.update(config,1,1,far,410000);
            assert(t.update(config,0,0,{},420000).action==Shortcut::none); // Long holds cancel.
            config.bindings[layout][z]={Shortcut::none,Shortcut::quick_save};
            t.reset(); t.update(config,0,0,{},0);
            t.update(config,1,1,near,1000); t.update(config,0,0,{},10000);
            t.update(config,2,2,far,20000);
            assert(t.update(config,1,2,far,30000).action==Shortcut::none);
            t.update(config,0,0,{},40000);
            assert(t.update(config,1,3,near,50000).action==Shortcut::none);
            t.update(config,0,0,{},60000);
            assert(t.update(config,1,4,far,70000).action==Shortcut::quick_save);
            t.reset(); t.update(config,0,0,{},0);
            t.update(config,1,1,near,1000);
            auto other=zone_rect(layout,(z+1)%zone_count(layout));
            Point outside{(other.x+other.w*.5f)*960,(other.y+other.h*.5f)*544};
            t.update(config,1,1,outside,10000);
            t.update(config,0,0,{},20000);
            assert(t.update(config,1,2,near,30000).action==Shortcut::none);
        }
    }
    config.layout=5; assert(!config.valid()); config.layout=0;
    config.bindings[0][0].single=Shortcut::count; assert(!config.valid());
    for(unsigned i=0;i<7;++i) {
        AutoResumeClock timer;
        timer.progress=true; timer.set_interval(i);
        timer.sample(1000,true,true);
        timer.sample(1000+timer.interval-1,true,true);
        for(int j=0;j<120;++j) timer.frame(8000,0);
        assert(!timer.due());
        timer.sample(1000+timer.interval,true,true); assert(timer.due());
        timer.set_interval((i+1)%7); assert(!timer.due() && !timer.active && timer.progress);
        timer.sample(2000000000,false,false); assert(!timer.due());
    }
    puts("All five layouts, single/double exclusion, swipes, multitouch, release gates and seven intervals passed");
}
