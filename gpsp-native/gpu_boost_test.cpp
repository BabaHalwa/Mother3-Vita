// SPDX-License-Identifier: GPL-2.0-only
#include "gpu_boost.h"
#include <cassert>
#include <vector>
#include <cstdio>
static int clock_mhz=111,write_rc=0,forced=0,reads=0;static std::vector<int> writes;
static int read_clock(){++reads;return clock_mhz;}
static int write_clock(int target){writes.push_back(target);if(write_rc>=0)clock_mhz=forced?forced:target;return write_rc;}
static void log(const char*,int,int,int,int){}
static front::GpuBoost fresh(int clock=111){clock_mhz=clock;write_rc=forced=reads=0;writes.clear();return {read_clock,write_clock,log};}
int main(){
 static_assert(front::recommended_gpu(1)==166&&front::recommended_gpu(4)==222);
 static_assert(front::cycle_shader(4)==0&&front::cycle_shader(0,-1)==4);
 auto gpu=fresh();gpu.configure(1,0);assert(gpu.pending()&&writes.empty());
 gpu.answer(false);const int read_count=reads;for(int i=0;i<10000;++i)gpu.configure(1,0);
 assert(!gpu.pending()&&writes.empty()&&reads==read_count);
 gpu.configure(0,0);gpu.configure(1,0);gpu.answer(true);assert(clock_mhz==166&&gpu.owned());
 gpu.configure(4,0);assert(clock_mhz==111&&gpu.pending());gpu.answer(true);assert(clock_mhz==222);
 gpu.configure(2,0);assert(clock_mhz==111&&!gpu.owned());
 gpu=fresh(222);gpu.configure(1,1);gpu.configure(4,1);gpu.shutdown();assert(writes.empty()&&clock_mhz==222);
 gpu=fresh();gpu.configure(1,1);gpu.configure(1,2);assert(clock_mhz==111&&!gpu.owned());
 gpu=fresh();gpu.configure(4,1);gpu.suspend();assert(clock_mhz==111);gpu.suspend();assert(writes.size()==2);
 gpu.resume();gpu.configure(4,1);assert(clock_mhz==222);gpu.resume();gpu.configure(4,1);assert(writes.size()==3);
 gpu.shutdown();assert(clock_mhz==111);
 gpu=fresh();gpu.configure(1,0);gpu.answer(true);gpu.suspend();gpu.resume();gpu.configure(1,0);assert(gpu.pending()&&clock_mhz==111);
 clock_mhz=222;gpu.answer(true);assert(!gpu.owned()&&writes.size()==2); // external raise while dialog open
 gpu=fresh();gpu.configure(4,1);clock_mhz=166;gpu.sample();gpu.shutdown();assert(writes.size()==1&&clock_mhz==166);
 gpu.suspend();gpu.resume();gpu.configure(4,1);assert(writes.size()==1); // yield across suspend
 gpu.configure(0,1);gpu.configure(4,1);assert(clock_mhz==222);gpu.shutdown();assert(clock_mhz==166);
 gpu=fresh();write_rc=-1;gpu.configure(1,1);assert(!gpu.owned()&&clock_mhz==111);gpu.shutdown();assert(writes.size()==1);
 gpu=fresh();forced=111;gpu.configure(1,1);assert(!gpu.owned());gpu.shutdown();assert(writes.size()==1); // rejected readback
 gpu=fresh();gpu.configure(1,1);write_rc=-1;gpu.shutdown();assert(!gpu.owned()&&clock_mhz==166);gpu.shutdown();assert(writes.size()==2);
 gpu=fresh(-1);gpu.configure(1,1);assert(writes.empty());
 puts("GPU Ask/Automatic/Off, switching, cancellation, external overrides, errors, readback, suspend/resume and restoration passed");
}
