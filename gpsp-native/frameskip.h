// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <algorithm>
#include <cstdint>

namespace front {
class FastFrameskip {
public:
    void reset() { *this=FastFrameskip{}; }
    void force_frame() { fresh=true; next=0; }
    unsigned display_hz() const { return hz; }
    bool render(std::uint64_t now,bool fast,unsigned mode) {
        const unsigned desired=mode==1?20:mode==2?60:automatic_hz;
        if (!fast || desired!=hz || mode!=previous_mode) {
            next=0; fresh=true;
            hz=desired; previous_mode=mode;
        }
        if (!fast || mode==2) { fresh=false; return true; }
        if (!fresh && now<next) return false;
        const auto interval=1000000u/hz;
        if (fresh || !next || now-next>=interval) next=now+interval;
        else next+=interval;
        fresh=false;
        return true;
    }
    void observe(std::uint64_t now,bool rendered,unsigned work_us,unsigned requested) {
        if (!began) began=now;
        ++frames;
        if (rendered) { rendered_us+=work_us; ++rendered_count; }
        else { skipped_us+=work_us; ++skipped_count; }
        if (now-began<500000) return;
        const double target=59.727501*requested;
        const double rate=frames*1000000.0/(now-began);
        const double base=skipped_count?double(skipped_us)/skipped_count:0;
        const double full=rendered_count?double(rendered_us)/rendered_count:0;
        const double projected=base+std::max(0.0,full-base)*60/target;
        const bool headroom=rendered_count && skipped_count && projected<.82*1000000/target;
        slow_windows=rate<target*.95?slow_windows+1:0;
        recovery_windows=headroom?recovery_windows+1:0;
        if (automatic_hz==60 && slow_windows>=2) {
            automatic_hz=30; slow_windows=recovery_windows=0;
        } else if (automatic_hz==30 && recovery_windows>=3) {
            automatic_hz=60; slow_windows=recovery_windows=0;
        }
        began=now;
        frames=rendered_count=skipped_count=0;
        rendered_us=skipped_us=0;
    }
private:
    bool fresh=true;
    unsigned automatic_hz=60,hz=60,previous_mode=0,slow_windows=0,recovery_windows=0;
    std::uint64_t next=0,began=0,rendered_us=0,skipped_us=0;
    unsigned frames=0,rendered_count=0,skipped_count=0;
};
}
