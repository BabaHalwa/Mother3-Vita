// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <algorithm>
#include <cstdint>
namespace front {
struct AutoSaveNotice {
    enum class Stage { idle, saving, saved, failed };
    Stage stage=Stage::idle;
    std::uint64_t entered=0,finished=0;
    static constexpr std::uint64_t hold=2000000,fade=300000;
    void start(std::uint64_t now,bool enabled) {
        stage=enabled?Stage::saving:Stage::idle;
        entered=now; finished=0;
    }
    void finish(std::uint64_t now,bool success,bool enabled) {
        if (!enabled) { stage=Stage::idle; return; }
        if (stage!=Stage::saving) return;
        stage=success?Stage::saved:Stage::failed; finished=now;
    }
    void tick(std::uint64_t now,bool enabled) {
        if (!enabled || (stage!=Stage::saving && stage!=Stage::idle && now-finished>=hold+fade))
            stage=Stage::idle;
    }
    float entry(std::uint64_t now,unsigned motion) const {
        const unsigned duration=motion==2?0:motion==1?90000:180000;
        return duration?std::min(1.f,float(now-entered)/duration):1.f;
    }
    float alpha(std::uint64_t now,unsigned motion) const {
        if (stage==Stage::idle) return 0;
        float value=entry(now,motion);
        if (stage!=Stage::saving && now-finished>hold)
            value*=motion==2?0:1-std::min(1.f,float(now-finished-hold)/fade);
        return value;
    }
};
}
