// SPDX-License-Identifier: GPL-2.0-only
#include "auto_resume.h"
#include <cassert>
#include <cstdio>

int main() {
    front::AutoResumeClock timer;
    std::uint64_t now=1000000;
    timer.sample(now,false,true); // Intro never starts the clock.
    now+=600000000; timer.sample(now,false,true);
    assert(!timer.active && !timer.due());
    timer.sample(now,true,true);
    for (int i=0;i<300;++i) { now+=1000000; timer.sample(now,true,true); }
    assert(timer.active==timer.interval && !timer.due());
    for (int i=0;i<120;++i) timer.frame(8000,0);
    assert(timer.due());
    timer.frame(22000,0); assert(!timer.due()); // Defer while pacing suffers.
    for (int i=0;i<120;++i) timer.frame(8000,0);
    timer.attempted(); assert(!timer.due());
    timer.completed(false); assert(timer.active==timer.interval);
    timer.sample(now,false,true); // Quick menu or suspension.
    now+=600000000; timer.sample(now,false,true);
    timer.sample(now,true,true); assert(timer.active==timer.interval);
    now+=10000000; timer.sample(now,true,true);
    for (int i=0;i<120;++i) timer.frame(8000,0);
    assert(timer.due());
    timer.completed(true); assert(!timer.active && !timer.due());
    now+=300000000; timer.sample(now,true,true);
    timer.sample(now,true,false); // Off resets pending periodic work.
    assert(!timer.active && !timer.due());
    now+=600000000; timer.sample(now,true,false);
    assert(!timer.active);
    timer.sample(now,true,true); // Re-enabling starts a fresh five minutes.
    now+=1000000; timer.sample(now,true,true);
    assert(timer.active==1000000);
    timer.reset(); assert(!timer.progress && !timer.due());
    puts("Auto-resume active-time, menu/suspend exclusion, Off and pacing deferral passed");
}
