// SPDX-License-Identifier: GPL-2.0-only
#include "diagnostic_log.h"
#include <cassert>
#include <string>
int main(){
    diagnostic::Events pending;
    pending.context(false,true);
    pending.context(true,true); // Enable while the quick menu is open.
    pending.context(true,false); // Return to gameplay before the worker is free.
    pending.add("wide_change eligible=1 border_px=0.00 margins_valid=1 sunflower=0\n");
    char batch[16384];diagnostic::Buffer out(batch,sizeof batch);
    assert(pending.pending());pending.flush(out);
    out.print("fps=%.3f frame=%llu\n",59.7275,1234567890123ull);out.finish();
    const std::string immutable=batch;
    assert(immutable.find("diagnostics=on context=menu")!=std::string::npos);
    assert(immutable.find("diagnostics=on context=gameplay")!=std::string::npos);
    assert(immutable.find("fps=59.727")!=std::string::npos);
    assert(immutable.find("1234567890123")!=std::string::npos);
    assert(!pending.pending());
    // A full event batch keeps its termination and reports lost observations.
    for(unsigned i=0;i<1000;++i)pending.add("frame=%u background eligibility changed\n",i);
    diagnostic::Buffer again(batch,sizeof batch);pending.flush(again);again.finish();
    assert(std::strstr(batch,"wide_events_coalesced="));
    char guarded[128];std::memset(guarded,42,sizeof guarded);
    diagnostic::Buffer small(guarded+8,80);
    small.print("%0200d",1);small.finish();
    assert(small.truncated && std::strstr(guarded+8,"diagnostics truncated"));
    for(unsigned i=0;i<8;++i)assert(guarded[i]==42);
    for(unsigned i=88;i<128;++i)assert(guarded[i]==42);
    std::puts("Menu enable/resume diagnostics, bounded batches, backlog and truncation passed");
}
