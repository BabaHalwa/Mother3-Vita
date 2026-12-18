// SPDX-License-Identifier: GPL-2.0-only
#include "auto_save_notice.h"
#include <cassert>
#include <cmath>
#include <cstdio>
int main() {
    front::AutoSaveNotice notice;
    using Stage=front::AutoSaveNotice::Stage;
    notice.start(1000000,true);
    assert(notice.stage==Stage::saving && notice.alpha(1000000,0)==0);
    assert(std::abs(notice.alpha(1090000,0)-.5f)<.001f);
    assert(std::abs(notice.alpha(1045000,1)-.5f)<.001f);
    assert(notice.alpha(1000000,2)==1);
    notice.tick(5000000,true); // A slow worker never becomes a false success.
    assert(notice.stage==Stage::saving);
    notice.finish(5000000,true,true);
    assert(notice.stage==Stage::saved && notice.alpha(7000000,0)==1);
    assert(std::abs(notice.alpha(7150000,0)-.5f)<.001f);
    assert(notice.alpha(7000001,2)==0);
    notice.tick(7300000,true); assert(notice.stage==Stage::idle);
    notice.start(8000000,true); notice.finish(8100000,false,true);
    assert(notice.stage==Stage::failed && notice.alpha(8200000,0)==1);
    notice.tick(8300000,false); assert(notice.stage==Stage::idle);
    notice.finish(8400000,true,true); assert(notice.stage==Stage::idle); // Don't resurrect disabled feedback.
    notice.start(9000000,false); notice.finish(9100000,true,false);
    assert(notice.stage==Stage::idle && notice.alpha(9200000,0)==0);
    puts("Auto-save worker acknowledgement, success/error hold/fade, reduced/off motion and disable passed");
}
