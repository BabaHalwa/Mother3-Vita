// SPDX-License-Identifier: GPL-2.0-only
#include "audio_stream.h"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace gpsp_audio;
int main() {
    constexpr unsigned rate=65536;
    constexpr double tau=6.283185307179586;
    std::vector<std::int16_t> input(rate*2);
    for (unsigned i=0;i<rate;++i) {
        input[2*i]=std::lround(12000*std::sin(tau*1000*i/rate));
        input[2*i+1]=std::lround(12000*std::sin(tau*12000*i/rate));
    }
    for (unsigned speed:{2u,3u,4u,5u}) {
        const auto run=[&](unsigned batch) {
            Resampler resampler;
            resampler.start(rate);
            resampler.prepare_fast();
            resampler.set_speed(speed);
            std::vector<Frame> output;
            for (unsigned offset=0;offset<rate;) {
                const auto count=std::min(batch,rate-offset);
                resampler.push(input.data()+2*offset,count,[&](Frame f) { output.push_back(f); });
                offset+=count;
            }
            assert(!resampler.clipped());
            return output;
        };
        const auto whole=run(rate),split=run(113);
        assert(whole==split);
        assert(std::abs(double(whole.size())-48000.0/speed)<2);
        double alias=0,signal=0;
        for (unsigned i=100;i<whole.size();++i) {
            alias+=double(whole[i][1])*whole[i][1];
            signal+=double(whole[i][0])*whole[i][0];
        }
        alias=std::sqrt(alias/(whole.size()-100));
        signal=std::sqrt(signal/(whole.size()-100));
        // At 2x the 12 kHz tone is at output Nyquist. At higher ratios it aliases.
        assert(alias<1500 && signal>4000);
        std::printf("%ux: %zu frames, 1 kHz input RMS %.1f, 12 kHz alias RMS %.1f, split batches identical\n",
                    speed,whole.size(),signal,alias);
    }
    const auto varying=[&](unsigned batch) {
        Resampler resampler;
        resampler.start(rate); resampler.prepare_fast();
        std::vector<Frame> output;
        for (double speed:{5.0,1.6,3.0,2.2,4.0,2.0}) {
            resampler.set_speed(speed);
            for (unsigned offset=0;offset<rate;) {
                const auto count=std::min(batch,rate-offset);
                resampler.push(input.data()+2*offset,count,[&](Frame f) { output.push_back(f); });
                offset+=count;
            }
        }
        return output;
    };
    assert(varying(rate)==varying(113));
    std::puts("Measured-speed changes preserve phase across callback boundaries");
}
