/* SPDX-License-Identifier: GPL-2.0-only */
#include "persistence.h"
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <zlib.h>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>

namespace persistence {
namespace {
constexpr char config[]="ux0:data/mother3/settings.dat";
constexpr char directory[]="ux0:data/mother3/states";
constexpr unsigned state_magic=0x53334d56, settings_magic=0x43334d56;
constexpr unsigned core_version=0x06d362f6, state_format=0x00010004, format_version=1;
struct StateHeader {
    std::uint32_t magic, version, rom, bios, core, format, size, checksum;
    std::uint64_t time;
};
struct SettingsHeader { std::uint32_t magic, version, size, checksum; };
static_assert(sizeof(StateHeader)==40 && sizeof(SettingsHeader)==16);
unsigned crc(const void* data, std::size_t size, unsigned seed=0) {
    return crc32(seed,static_cast<const Bytef*>(data),size);
}
unsigned checksum(StateHeader h,const Thumbnail& image,const std::vector<std::uint8_t>& state) {
    h.checksum=0;
    return crc(state.data(),state.size(),crc(image.data(),sizeof image,crc(&h,sizeof h)));
}
struct Block { const void* data; std::size_t size; };

bool save_file(const std::string& path,std::initializer_list<Block> blocks) {
    const auto temporary=path+".tmp", backup=path+".bak";
    const auto fd=sceIoOpen(temporary.c_str(),SCE_O_WRONLY|SCE_O_CREAT|SCE_O_TRUNC,0666);
    if (fd<0) return false;
    bool ok=true;
    for (auto block : blocks) {
        auto* data=static_cast<const std::uint8_t*>(block.data);
        while (block.size) {
            const auto count=sceIoWrite(fd,data,block.size);
            if (count<=0) { ok=false; break; }
            data+=count;
            block.size-=count;
        }
        if (!ok) break;
    }
    if (ok) ok=sceIoSyncByFd(fd,0)>=0;
    ok=sceIoClose(fd)>=0 && ok;
    if (!ok) return false;
    SceIoStat stat{};
    if (sceIoGetstat(path.c_str(),&stat)>=0) {
        sceIoRemove(backup.c_str());
        if (sceIoRename(path.c_str(),backup.c_str())<0) return false;
    }
    return sceIoRename(temporary.c_str(),path.c_str())>=0;
}
bool exists(const std::string& path) {
    SceIoStat stat{};
    return sceIoGetstat(path.c_str(),&stat)>=0;
}
bool read_state(const std::string& path,Slot& slot,std::vector<std::uint8_t>& data) {
    auto* file=std::fopen(path.c_str(),"rb");
    if (!file) return false;
    StateHeader h{};
    bool valid=std::fread(&h,sizeof h,1,file)==1 && h.magic==state_magic && h.version==format_version &&
        h.rom==rom_crc && h.bios==bios_crc && h.core==core_version && h.format==state_format &&
        h.size==data.size() && h.time<4102444800ull;
    if (valid) valid=std::fread(slot.picture.data(),sizeof slot.picture,1,file)==1 &&
        std::fread(data.data(),data.size(),1,file)==1 && std::fgetc(file)==EOF &&
        h.checksum==checksum(h,slot.picture,data);
    std::fclose(file);
    if (valid) slot.time=h.time;
    return valid;
}

std::uint32_t u32(const std::uint8_t* p) {
    return std::uint32_t(p[0]) | std::uint32_t(p[1])<<8 | std::uint32_t(p[2])<<16 | std::uint32_t(p[3])<<24;
}
// Match the core's fixed BSON layout before handing bytes to its reader.
bool layout(const std::uint8_t* data,const std::uint8_t* expected,std::size_t n,unsigned depth) {
    if (depth>12 || n<5 || u32(data)!=n || u32(expected)!=n || data[n-1] || expected[n-1]) return false;
    std::size_t i=4;
    while (i<n-1) {
        const auto type=expected[i];
        if (data[i++]!=type) return false;
        const auto key=i;
        while (i<n-1 && expected[i]) ++i;
        if (i==n-1 || std::memcmp(data+key,expected+key,i-key+1)) return false;
        ++i;
        if (n-1-i<4) return false;
        if (type==0x10) { i+=4; continue; }
        const auto length=u32(expected+i);
        if (u32(data+i)!=length) return false;
        if (type==3 || type==4) {
            if (length>n-1-i || !layout(data+i,expected+i,length,depth+1)) return false;
            i+=length;
        } else if (type==5) {
            if (n-1-i<5 || length>n-1-i-5 || data[i+4]!=expected[i+4]) return false;
            i+=5+length;
        } else return false;
    }
    return i==n-1;
}
}

bool matching_state_layout(const std::vector<std::uint8_t>& input,const std::vector<std::uint8_t>& reference) {
    return input.size()==reference.size() && layout(input.data(),reference.data(),input.size(),0);
}
bool load_settings(quick::Settings& settings) {
    for (const auto& path : {std::string(config),std::string(config)+".bak"}) {
        auto* file=std::fopen(path.c_str(),"rb");
        if (!file) continue;
        SettingsHeader h{};
        quick::Settings candidate;
        constexpr auto v110_size=offsetof(quick::Settings,menu_style);
        constexpr auto v111_size=offsetof(quick::Settings,startup_intro);
        constexpr auto v20_size=offsetof(quick::Settings,shader);
        constexpr auto v201_size=offsetof(quick::Settings,touchscreen);
        constexpr auto v202_size=offsetof(quick::Settings,fast_speed);
        constexpr auto v202_refined_size=offsetof(quick::Settings,fast_frameskip);
        const bool ok=std::fread(&h,sizeof h,1,file)==1 && h.magic==settings_magic &&
            h.version==format_version &&
            (h.size==sizeof candidate || h.size==v110_size || h.size==v111_size ||
             h.size==v20_size || h.size==v201_size || h.size==v202_size ||
             h.size==v202_refined_size) &&
            std::fread(&candidate,h.size,1,file)==1 && std::fgetc(file)==EOF &&
            h.checksum==crc(&candidate,h.size) && candidate.valid();
        std::fclose(file);
        if (ok) { settings=candidate; return true; }
    }
    return false;
}

void Job::run() {
    if (write_settings) {
        const SettingsHeader h{settings_magic,format_version,sizeof settings,crc(&settings,sizeof settings)};
        settings_saved=save_file(config,{{&h,sizeof h},{&settings,sizeof settings}});
    }
    if (!scan && action==quick::Action::none) return;
    sceIoMkdir(directory,0777);
    const auto path_for=[](unsigned i) { return std::string(directory)+"/slot-"+std::to_string(i+1)+".dat"; };
    const auto path=path_for(slot), backup=path+".bak";
    auto populate=[&](unsigned i) {
        const auto name=path_for(i), old=name+".bak";
        auto& entry=slots[i];
        entry={};
        const bool valid=read_state(name,entry,state) || read_state(old,entry,state);
        entry.present=valid || exists(name) || exists(old);
        return valid;
    };
    if (scan) for (unsigned i=0;i<slots.size();++i) populate(i);
    if (action==quick::Action::load) success=populate(slot);
    if (action==quick::Action::save) {
        StateHeader h{state_magic,format_version,rom_crc,bios_crc,core_version,state_format,
                      static_cast<unsigned>(state.size()),0,static_cast<std::uint64_t>(std::time(nullptr))};
        h.checksum=checksum(h,picture,state);
        success=save_file(path,{{&h,sizeof h},{picture.data(),sizeof picture},{state.data(),state.size()}});
        if (success) slots[slot]={true,h.time,picture};
    }
    if (action==quick::Action::erase) {
        success=(!exists(backup) || sceIoRemove(backup.c_str())>=0) &&
                (!exists(path) || sceIoRemove(path.c_str())>=0);
        if (success) slots[slot]={};
    }
}
}
