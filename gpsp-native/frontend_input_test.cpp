// SPDX-License-Identifier: GPL-2.0-only
#include "frontend_input.h"
#include <cassert>
#include <cstdio>
using namespace front;
int main() {
    for (float x:{200.f,750.f}) {
        TouchTracker t;
        auto e=t.update(1,7,{x,240},1000);
        assert(e.pressed && e.held && !e.tap);
        for (unsigned k=0;k<5;++k) {
            e=t.update(1,7,{x,240},2000+k*1000);
            assert(!e.pressed && !e.released && !e.double_side);
        }
        e=t.update(0,0,{},20000); assert(e.tap && !e.double_side);
        t.update(1,8,{x+1,239},100000);
        e=t.update(0,0,{},130000); assert(e.double_side==(x<480?-1:1));
        assert(!t.update(0,0,{},140000).tap);
        t.reset();
        assert(!t.update(1,7,{x,240},200000).held);
        t.update(0,0,{},210000);
        t.update(1,7,{x,240},220000);
        e=t.update(0,0,{},500000); assert(!e.tap);
        t.update(1,8,{x,240},510000);
        t.update(1,8,{x+40,240},520000);
        e=t.update(0,0,{},530000); assert(!e.tap);
        t.update(1,9,{x,240},540000);
        assert(t.update(2,9,{x,240},550000).cancelled);
        assert(!t.update(1,9,{x,240},560000).held);
        assert(!t.update(0,0,{},570000).tap);
        t.update(1,9,{x,240},580000);
        assert(t.update(1,10,{x,240},590000).cancelled);
        t.update(0,0,{},600000);
        t.update(1,0,{470,240},610000);
        assert(!t.update(0,0,{},620000).double_side);
        t.update(1,0,{490,240},630000);
        assert(!t.update(0,0,{},640000).double_side);
    }
    TouchTracker t;
    t.update(1,1,{200,240},1000); t.update(0,0,{},2000);
    t.update(1,1,{750,240},3000);
    assert(!t.update(0,0,{},4000).double_side);
    t.update(1,2,{200,240},10000);
    t.update(1,2,{200,240},3000000);
    assert(!t.update(0,0,{},3010000).tap);
    for (unsigned speed:{1u,2u}) {
        SpeedClock c; c.reset(12345,speed);
        unsigned presented=0;
        for (unsigned n=0;n<100000;++n) { presented+=c.present(); c.advance(); }
        assert(c.deadline==12345+100000*SpeedClock::ticks*1000000/(SpeedClock::hz*speed));
        assert(presented==100000/speed);
        c.reset(88888,3-speed);
        assert(c.fraction==0 && c.deadline==88888 && c.present());
    }
    std::puts("Touch taps, repeated contacts, blocked contacts, long holds, drags, neutral zone, multitouch and rational 1x/2x timing passed");
}
