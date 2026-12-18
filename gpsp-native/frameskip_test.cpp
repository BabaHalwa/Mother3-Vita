// SPDX-License-Identifier: GPL-2.0-only
#include "frameskip.h"
#include <cassert>
#include <cstdio>
int main() {
    for (unsigned mode:{0u,1u,2u}) {
        front::FastFrameskip policy;
        unsigned rendered=0;
        for (unsigned i=0;i<1200;++i)
            rendered+=policy.render(1000000+std::uint64_t(i)*1000000/120,true,mode);
        if (mode==0) assert(rendered>=599 && rendered<=601);
        if (mode==1) assert(rendered>=199 && rendered<=201);
        if (mode==2) assert(rendered==1200);
        assert(policy.render(11000001,false,mode));
        policy.force_frame();
        assert(policy.render(11000002,true,mode));
    }
    front::FastFrameskip adaptive;
    unsigned hz=60;
    for (unsigned frame=0;frame<200;++frame) {
        const auto now=1000000+std::uint64_t(frame)*10000;
        const bool render=adaptive.render(now,true,0);
        adaptive.observe(now,render,render?8000:5000,5);
        hz=adaptive.display_hz();
        if (frame<90) assert(hz==60);
    }
    assert(hz==30);
    for (unsigned frame=0;frame<900;++frame) {
        const auto now=3000000+std::uint64_t(frame)*3334;
        const bool render=adaptive.render(now,true,0);
        adaptive.observe(now,render,render?1500:500,5);
    }
    adaptive.render(6100000,true,0);
    assert(adaptive.display_hz()==60);
    adaptive.reset();
    assert(adaptive.render(6100001,true,0));
    std::puts("Automatic 60/30 hysteresis, Aggressive 20 Hz, Off, normal-speed rendering and fresh-frame reset passed");
}
