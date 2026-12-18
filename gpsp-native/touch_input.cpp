// SPDX-License-Identifier: GPL-2.0-only
#include "touch_input.h"
#include <psp2/touch.h>
#include <cstdio>
namespace front {
namespace { TouchTracker tracker; ZoneGestures zones; SceTouchPanelInfo panel{}; bool ready=false; }
bool start_touch() {
    const int info=sceTouchGetPanelInfo(SCE_TOUCH_PORT_FRONT,&panel);
    ready=info>=0 && panel.maxDispX>panel.minDispX && panel.maxDispY>panel.minDispY &&
        sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT,SCE_TOUCH_SAMPLING_STATE_START)>=0;
    std::fprintf(stderr,"touch_front=%s\n",ready?"active":"unavailable");
    reset_touch();
    return ready;
}
void stop_touch() {
    if (ready) sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT,SCE_TOUCH_SAMPLING_STATE_STOP);
    ready=false; reset_touch();
}
void reset_touch() { tracker.reset(); zones.reset(); }
TouchTrigger gameplay_shortcut(const TouchEvent& event,const TouchConfig& config,std::uint64_t now) {
    return zones.update(config,event.contacts,event.finger,event.point,now);
}
TouchEvent poll_touch(std::uint64_t now) {
    SceTouchData data{};
    if (!ready || sceTouchPeek(SCE_TOUCH_PORT_FRONT,&data,1)<=0) { reset_touch(); return {}; }
    const auto& finger=data.report[0];
    Point p{std::clamp((finger.x-panel.minDispX)*959.f/(panel.maxDispX-panel.minDispX),0.f,959.f),
            std::clamp((finger.y-panel.minDispY)*543.f/(panel.maxDispY-panel.minDispY),0.f,543.f)};
    auto event=tracker.update(data.reportNum,finger.id,p,now);
    event.contacts=data.reportNum;
    event.finger=finger.id;
    return event;
}
}
