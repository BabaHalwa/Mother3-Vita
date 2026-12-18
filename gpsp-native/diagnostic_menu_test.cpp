// SPDX-License-Identifier: GPL-2.0-only
#include "quick_menu.h"
#include "diagnostic_log.h"
#include <cassert>
#include <string>
int main(){
    quick::Menu menu;assert(menu.init());
    menu.settings.motion=2;menu.settings.diagnostics=0;
    std::uint64_t now=1000000;
    const auto tick=[&]{menu.animate(now+=300000);};
    tick();menu.toggle();tick();
    diagnostic::Events events;events.context(menu.settings.diagnostics,menu.open);
    for(unsigned i=0;i<6;++i)menu.input(SCE_CTRL_DOWN);
    menu.input(SCE_CTRL_CROSS);tick(); // System
    for(unsigned i=0;i<3;++i)menu.input(SCE_CTRL_DOWN);
    menu.input(SCE_CTRL_CROSS);tick(); // Diagnostics
    assert(menu.settings.diagnostics==1);
    events.context(menu.settings.diagnostics,menu.open);
    menu.toggle();tick();assert(!menu.open && menu.position==0);
    events.context(menu.settings.diagnostics,menu.open);
    // Same bounded batch submitted by gameplay to the storage worker.
    char batch[16384];diagnostic::Buffer output(batch,sizeof batch);
    events.flush(output);output.print("fps=59.73\nwide_state eligible=1 border_px=0.00 margins_valid=1 sunflower=0\n");output.finish();
    const std::string text=batch;
    assert(text.find("diagnostics=on context=gameplay")!=std::string::npos);
    assert(text.find("fps=")!=std::string::npos && text.find("wide_state")!=std::string::npos);
    assert(!output.truncated);
    std::puts("Actual System menu: Diagnostics enabled, menu closed, gameplay batch populated");
}
