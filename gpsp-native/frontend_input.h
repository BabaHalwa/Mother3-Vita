// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace front {
struct Point { float x=0,y=0; };
struct TouchEvent {
    Point point;
    unsigned contacts=0,finger=0;
    bool pressed=false, held=false, released=false, moved=false, tap=false, cancelled=false;
    int double_side=0;
};
class TouchTracker {
public:
    void reset() { *this=TouchTracker{}; blocked=true; }
    TouchEvent update(unsigned count,unsigned finger,Point p,std::uint64_t now) {
        TouchEvent event;
        event.point=p;
        if (blocked) { if (!count) blocked=false; return event; }
        if (count>1 || (down && count && finger!=id)) {
            down=false; blocked=count!=0; previous_side=0; event.cancelled=true; return event;
        }
        if (count==1) {
            if (!down) { down=true; id=finger; origin=p; started=now; invalid=false; event.pressed=true; }
            if (distance(origin,p)>32 || now-started>200000) invalid=true;
            event.held=true; event.moved=distance(origin,p)>4;
            position=p;
            return event;
        }
        if (!down) return event;
        down=false; event.point=position; event.released=true;
        event.tap=!invalid && now-started<=200000 && distance(origin,position)<=32;
        const int side=position.x<456?-1:position.x>504?1:0;
        if (event.tap && side && side==side_of(origin)) {
            if (previous_side==side && now-last_tap<=300000 && distance(previous,position)<=32) {
                event.double_side=side; previous_side=0;
            } else { previous_side=side; last_tap=now; previous=position; }
        } else previous_side=0;
        return event;
    }
private:
    static float distance(Point a,Point b) { return std::hypot(a.x-b.x,a.y-b.y); }
    static int side_of(Point p) { return p.x<456?-1:p.x>504?1:0; }
    bool down=false,blocked=false,invalid=false;
    unsigned id=0;
    Point origin,position,previous;
    std::uint64_t started=0,last_tap=0;
    int previous_side=0;
};
class ZoneContacts {
public:
    void reset() { *this=ZoneContacts{}; blocked=true; }
    int update(unsigned count,unsigned finger,Point p,std::uint64_t now) {
        if (blocked) { if (!count) blocked=false; return 0; }
        if (count>1 || (down && count && finger!=id)) { reset(); return 0; }
        if (!count) {
            if (down) {
                pending=valid && now-start<=400000?zone:0;
                lifted=now;
                down=false;
            }
            return 0;
        }
        const int side=p.x<456?-1:p.x>504?1:0;
        if (down) {
            if ((side && side!=zone) || now-start>400000) valid=false;
            return 0;
        }
        if (side && pending==side && now-lifted<=400000) {
            reset(); return side;
        }
        down=true; id=finger; zone=side; start=now; pending=0;
        valid=side!=0;
        return 0;
    }
private:
    bool down=false,blocked=false,valid=false;
    unsigned id=0;
    int zone=0,pending=0;
    std::uint64_t start=0,lifted=0;
};
struct SpeedClock {
    static constexpr std::uint64_t ticks=280896, hz=16777216;
    std::uint64_t deadline=0, fraction=0;
    unsigned speed=1, phase=0;
    void reset(std::uint64_t now,unsigned multiplier) {
        deadline=now; fraction=0; speed=multiplier; phase=0;
    }
    bool present() { const bool show=phase==0; phase=(phase+1)%speed; return show; }
    void advance() {
        fraction+=ticks*1000000;
        deadline+=fraction/(hz*speed);
        fraction%=hz*speed;
    }
};
struct PresentationClock {
    std::uint64_t next=0;
    void reset() { next=0; }
    bool due(std::uint64_t now) {
        if (now<next) return false;
        if (!next || now-next>=16667) next=now+16667;
        else next+=16667;
        return true;
    }
};
struct AchievedSpeed {
    std::uint64_t start=0;
    unsigned frames=0;
    double ratio=1;
    bool sampled=false;
    void reset(std::uint64_t now,unsigned requested) { start=now; frames=0; ratio=requested; sampled=false; }
    bool frame(std::uint64_t now,unsigned requested) {
        ++frames;
        if (now-start<100000) return false;
        const double measured=frames*1000000.0*SpeedClock::ticks/(double(SpeedClock::hz)*(now-start));
        const auto bounded=std::clamp(measured,.5,double(requested));
        ratio=sampled?(ratio+bounded)*.5:bounded;
        sampled=true;
        start=now; frames=0;
        return true;
    }
};
}
