// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cstdint>

namespace front {
// Feed the existing frame-loop timestamp. UI/suspend gaps never accumulate.
struct AutoResumeClock {
    inline static constexpr unsigned seconds[]{30,60,120,180,240,300,600};
    std::uint64_t interval=300000000;
    void set_interval(unsigned index) {
        const std::uint64_t next=std::uint64_t(seconds[index])*1000000;
        if (next!=interval) { interval=next; active=retry_at=0; healthy=0; running=false; }
    }
    std::uint64_t active=0,last=0,retry_at=0;
    unsigned healthy=0;
    bool running=false,progress=false;
    void sample(std::uint64_t now,bool gameplay,bool enabled) {
        if (!enabled) { active=retry_at=0; healthy=0; }
        else if (running && gameplay && now>=last) active+=now-last;
        last=now;
        running=gameplay && enabled;
    }
    void frame(unsigned cost,unsigned late) {
        progress=true;
        if (cost<15700 && late<2000) { if (healthy<120) ++healthy; }
        else healthy=0;
    }
    bool due() const { return progress && active>=interval && active>=retry_at && healthy>=120; }
    void attempted() { retry_at=active+10000000; healthy=0; }
    void completed(bool success) { if (success) active=retry_at=0; }
    void reset() { active=retry_at=0; healthy=0; running=progress=false; }
};
}
