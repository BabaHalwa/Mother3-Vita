// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace diagnostic {
// Fixed memory only: no FILE allocation, libc memory-stream callbacks or I/O.
class Buffer {
    char* data_; std::size_t capacity_, used_=0;
public:
    bool truncated=false;
    Buffer(char* data,std::size_t size):data_(data),capacity_(size){if(size)data[0]=0;}
    void print(const char* format,...) __attribute__((format(printf,2,3))) {
        if (!capacity_ || used_>=capacity_-1) {truncated=true;return;}
        va_list args;va_start(args,format);
        const int count=std::vsnprintf(data_+used_,capacity_-used_,format,args);va_end(args);
        if(count<0){truncated=true;return;}
        if(std::size_t(count)>=capacity_-used_)truncated=true;
        used_+=std::min(std::size_t(count),capacity_-used_-1);
    }
    void append(const char* text){print("%s",text);}
    void finish(){
        if(truncated && capacity_>32){
            constexpr char marker[]="\n[diagnostics truncated]\n";
            std::memcpy(data_+capacity_-sizeof marker,marker,sizeof marker);
        }
    }
};
class Events {
    char data_[4096]{};
    std::size_t used_=0;
    unsigned lost_=0;
    int enabled_=-1,menu_=-1;
public:
    void context(bool enabled,bool menu){
        if(enabled_==int(enabled)&&menu_==int(menu))return;
        enabled_=enabled;menu_=menu;
        add("diagnostics=%s context=%s\n",enabled?"on":"off",menu?"menu":"gameplay");
    }
    void add(const char* format,...) __attribute__((format(printf,2,3))){
        if(used_>=sizeof data_-256){++lost_;return;}
        va_list args;va_start(args,format);
        const int n=std::vsnprintf(data_+used_,sizeof data_-used_,format,args);va_end(args);
        if(n>0)used_+=std::min(std::size_t(n),sizeof data_-used_-1);
    }
    bool pending()const{return used_!=0;}
    void flush(Buffer& out){out.append(data_);if(lost_)out.print("wide_events_coalesced=%u\n",lost_);used_=lost_=0;data_[0]=0;}
};
}
