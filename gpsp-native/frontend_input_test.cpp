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
    for (unsigned speed:{1u,2u,3u,4u,5u}) {
        SpeedClock c; c.reset(12345,speed);
        unsigned presented=0;
        for (unsigned n=0;n<100000;++n) { presented+=c.present(); c.advance(); }
        assert(c.deadline==12345+100000*SpeedClock::ticks*1000000/(SpeedClock::hz*speed));
        assert(presented==(100000+speed-1)/speed);
        c.reset(88888,speed==1?5:1);
        assert(c.fraction==0 && c.deadline==88888 && c.present());
    }
    for (float x:{100.f,800.f}) {
        const int side=x<480?-1:1;
        ZoneContacts z;
        assert(!z.update(1,1,{x,100},1000));
        assert(!z.update(1,1,{x+30,190},100000));
        assert(!z.update(0,0,{},180000));
        assert(z.update(1,9,{x+100,450},550000)==side); // distant second down
        for (int i=0;i<100;++i) assert(!z.update(1,9,{x+100,450},551000+i));
        assert(!z.update(0,0,{},560000));
        assert(!z.update(1,3,{x,100},570000));
        assert(!z.update(0,0,{},580000));
        assert(z.update(1,4,{x,200},590000)==side);
    }
    ZoneContacts zone;
    zone.update(1,1,{100,100},1000);
    zone.update(1,1,{100,100},500000);
    zone.update(0,0,{},510000);
    assert(!zone.update(1,2,{120,100},520000));
    zone.update(1,2,{800,100},530000); // first contact crosses zones
    zone.update(0,0,{},540000);
    assert(!zone.update(1,3,{100,100},550000));
    zone.update(2,3,{100,100},560000);
    assert(!zone.update(1,3,{100,100},570000));
    zone.update(0,0,{},580000);
    zone.update(1,4,{100,100},590000);
    zone.update(0,0,{},600000);
    assert(!zone.update(1,5,{100,100},1100000)); // expired
    zone.reset();
    assert(!zone.update(1,5,{100,100},1200000));
    zone.update(0,0,{},1300000);
    for (unsigned guest_hz:{60u,80u,100u,120u,179u,239u,299u}) {
        PresentationClock wall;
        unsigned shown=0;
        for (unsigned frame=0;frame<guest_hz*10;++frame)
            shown+=wall.due(1000000+std::uint64_t(frame)*1000000/guest_hz);
        assert(shown>=599 && shown<=601); // approximately 60 output FPS regardless of guest rate
    }
    PresentationClock late;
    assert(late.due(1000000));
    assert(late.due(2000000));
    assert(!late.due(2000001)); // no backlog burst
    AchievedSpeed measured;
    measured.reset(1000000,5);
    for (unsigned i=1;i<=12;++i) measured.frame(1000000+i*8334,5);
    assert(measured.ratio>1.95 && measured.ratio<2.05);
    std::puts("Zone gestures, true release, distant/swiping taps, repeated activation guards, 1x-5x deadlines and 60 Hz presentation passed");
    std::puts("Touch taps, repeated contacts, blocked contacts, long holds, drags, neutral zone, multitouch and rational 1x-5x timing passed");
}
