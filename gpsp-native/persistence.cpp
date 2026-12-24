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
#include <chrono>

namespace persistence {
namespace {
constexpr char config[]="ux0:data/mother3/settings.dat";

constexpr unsigned state_magic=0x53334d56, settings_magic=0x43334d56;
constexpr unsigned core_version=0x06d362f6, state_format=0x00010004, format_version=1;
struct StateHeader {
    std::uint32_t magic, version, rom, bios, core, format, size, checksum;
    std::uint64_t time;
};
struct SettingsHeader { std::uint32_t magic, version, size, checksum; };
struct AutoHeader { StateHeader state; std::uint32_t stored_size, battery; };
static_assert(sizeof(AutoHeader)==48);
static_assert(sizeof(StateHeader)==40 && sizeof(SettingsHeader)==16);
unsigned crc(const void* data, std::size_t size, unsigned seed=0) {
    return crc32(seed,static_cast<const Bytef*>(data),size);
}
unsigned checksum(StateHeader h,const Thumbnail& image,const std::vector<std::uint8_t>& state) {
    h.checksum=0;
    return crc(state.data(),state.size(),crc(image.data(),sizeof image,crc(&h,sizeof h)));
}
struct Block { const void* data; std::size_t size; };
bool exists(const std::string& path);

bool save_file(const std::string& path,std::initializer_list<Block> blocks,
               const std::atomic<bool>* enabled=nullptr) {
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
    if (enabled && !enabled->load(std::memory_order_acquire)) return false;
    SceIoStat stat{};
    if (sceIoGetstat(path.c_str(),&stat)>=0) {
        sceIoRemove(backup.c_str());
        if (sceIoRename(path.c_str(),backup.c_str())<0) return false;
    }
    if (sceIoRename(temporary.c_str(),path.c_str())>=0) return true;
    // A failed replacement must leave the last checkpoint available at its path.
    if (!exists(path)) sceIoRename(backup.c_str(),path.c_str());
    return false;
}
bool exists(const std::string& path) {
    SceIoStat stat{};
    return sceIoGetstat(path.c_str(),&stat)>=0;
}
bool read_state(const std::string& path,Slot& slot,std::vector<std::uint8_t>& data,unsigned expected_rom) {
    auto* file=std::fopen(path.c_str(),"rb");
    if (!file) return false;
    StateHeader h{};
    bool valid=std::fread(&h,sizeof h,1,file)==1 && h.magic==state_magic && h.version==format_version &&
        h.rom==expected_rom && h.bios==bios_crc && h.core==core_version && h.format==state_format &&
        h.size==data.size() && h.time<4102444800ull;
    if (valid) valid=std::fread(slot.picture.data(),sizeof slot.picture,1,file)==1 &&
        std::fread(data.data(),data.size(),1,file)==1 && std::fgetc(file)==EOF &&
        h.checksum==checksum(h,slot.picture,data);
    std::fclose(file);
    if (valid) slot.time=h.time;
    return valid;
}

using Clock=std::chrono::steady_clock;
unsigned elapsed(Clock::time_point start) {
    return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-start).count();
}
unsigned auto_checksum(AutoHeader h,const Thumbnail& image,const std::vector<std::uint8_t>& packed) {
    h.state.checksum=0;
    return crc(packed.data(),packed.size(),crc(image.data(),sizeof image,crc(&h,sizeof h)));
}
bool read_auto(const std::string& path,Job& job) {
    auto* file=std::fopen(path.c_str(),"rb");
    if (!file) return false;
    AutoHeader h{};
    auto& s=h.state;
    bool ok=std::fread(&h,sizeof h,1,file)==1 && s.magic==state_magic && s.version==2 &&
        s.rom==job.rom_identity && s.bios==bios_crc && s.core==core_version && s.format==state_format &&
        s.size==job.state.size() && s.time<4102444800ull && h.stored_size>0 &&
        h.stored_size<=compressBound(job.state.size()) &&
        h.battery==crc(job.battery.data(),job.battery.size());
    std::vector<std::uint8_t> packed;
    if (ok) {
        packed.resize(h.stored_size);
        ok=std::fread(job.resume.picture.data(),sizeof job.resume.picture,1,file)==1 &&
            std::fread(packed.data(),packed.size(),1,file)==1 && std::fgetc(file)==EOF &&
            s.checksum==auto_checksum(h,job.resume.picture,packed);
    }
    std::fclose(file);
    if (ok) {
        uLongf size=job.state.size();
        ok=uncompress(job.state.data(),&size,packed.data(),packed.size())==Z_OK && size==job.state.size();
    }
    if (ok) { job.resume.present=true; job.resume.time=s.time; }
    return ok;
}
void auto_state(Job& job) {
    const std::string path=job.state_root+"/auto-resume.dat";
    job.success=false;
    job.pack_us=job.io_us=0;
    const auto start=Clock::now();
    if (job.action==quick::Action::load) {
        job.resume={};
        job.success=read_auto(path,job) || read_auto(path+".bak",job);
        job.io_us=elapsed(start);
    } else if (job.action==quick::Action::save) {
        if (job.automatic_enabled && !job.automatic_enabled->load(std::memory_order_acquire)) return;
        std::vector<std::uint8_t> packed(compressBound(job.state.size()));
        uLongf size=packed.size();
        if (compress2(packed.data(),&size,job.state.data(),job.state.size(),Z_BEST_SPEED)!=Z_OK) return;
        packed.resize(size);
        AutoHeader h{{state_magic,2,job.rom_identity,bios_crc,core_version,state_format,
                      static_cast<unsigned>(job.state.size()),0,static_cast<std::uint64_t>(std::time(nullptr))},
                     static_cast<unsigned>(size),crc(job.battery.data(),job.battery.size())};
        h.state.checksum=auto_checksum(h,job.picture,packed);
        job.pack_us=elapsed(start);
        const auto write=Clock::now();
        job.success=save_file(path,{{&h,sizeof h},{job.picture.data(),sizeof job.picture},{packed.data(),packed.size()}},
                              job.automatic_enabled);
        job.io_us=elapsed(write);
    }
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
void select_rom(unsigned crc,const char* root){rom_crc=crc;state_directory=std::string(root)+"/states";}

bool load_settings(quick::Settings& settings,bool* repaired) {
    if (repaired) *repaired=false;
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
        constexpr auto v202_frameskip_size=offsetof(quick::Settings,auto_resume);
        constexpr auto v202_resume_size=offsetof(quick::Settings,auto_interval);
        constexpr auto v202_layout_size=offsetof(quick::Settings,auto_notifications);
        constexpr auto v211_size=offsetof(quick::Settings,gpu_boost);
        constexpr auto v_gpu_size=offsetof(quick::Settings,language);
        constexpr auto v_multilingual_size=offsetof(quick::Settings,language_choices);
        constexpr auto v22_size=offsetof(quick::Settings,confirmation_sound);
        constexpr auto v23_size=offsetof(quick::Settings,confirm_before_loading);
        const bool ok=std::fread(&h,sizeof h,1,file)==1 && h.magic==settings_magic &&
            h.version==format_version &&
            (h.size==sizeof candidate || h.size==v110_size || h.size==v111_size ||
             h.size==v20_size || h.size==v201_size || h.size==v202_size ||
             h.size==v202_refined_size || h.size==v202_frameskip_size || h.size==v202_resume_size || h.size==v202_layout_size || h.size==v211_size || h.size==v_gpu_size || h.size==v_multilingual_size || h.size==v22_size || h.size==v23_size) &&
            std::fread(&candidate,h.size,1,file)==1 && std::fgetc(file)==EOF &&
            h.checksum==crc(&candidate,h.size);
        std::fclose(file);
        if (ok) {
            const bool fixed=candidate.repair_touch();
            if (!candidate.valid()) continue;
            if (repaired) *repaired=fixed;
            // Old builds used one master touchscreen toggle. Preserve its disabled
            // behavior while allowing navigation and gameplay to diverge now.
            if (h.size<=v202_resume_size && !candidate.touchscreen) candidate.touch_shortcuts=0;
            settings=candidate; return true;
        }
    }
    return false;
}

void Job::run() {
    if (write_settings) {
        const SettingsHeader h{settings_magic,format_version,sizeof settings,crc(&settings,sizeof settings)};
        settings_saved=save_file(config,{{&h,sizeof h},{&settings,sizeof settings}});
    }
    if (!scan && action==quick::Action::none) return;
    sceIoMkdir(state_root.c_str(),0777);
    if (automatic) { auto_state(*this); return; }
    const auto path_for=[&](unsigned i) { return quick?state_root+"/quick-save.dat":
        state_root+"/slot-"+std::to_string(i+1)+".dat"; };
    const auto path=path_for(slot), backup=path+".bak";
    auto populate=[&](unsigned i) {
        const auto name=path_for(i), old=name+".bak";
        auto& entry=quick?quick_slot:slots[i];
        entry={};
        const bool valid=read_state(name,entry,state,rom_identity) || read_state(old,entry,state,rom_identity);
        entry.present=valid || exists(name) || exists(old);
        return valid;
    };
    if (scan) for (unsigned i=0;i<slots.size();++i) populate(i);
    if (action==quick::Action::load) success=populate(slot);
    if (action==quick::Action::save) {
        StateHeader h{state_magic,format_version,rom_identity,bios_crc,core_version,state_format,
                      static_cast<unsigned>(state.size()),0,static_cast<std::uint64_t>(std::time(nullptr))};
        h.checksum=checksum(h,picture,state);
        success=save_file(path,{{&h,sizeof h},{picture.data(),sizeof picture},{state.data(),state.size()}});
        if (success) (quick?quick_slot:slots[slot])={true,h.time,picture};
    }
    if (action==quick::Action::erase) {
        success=(!exists(backup) || sceIoRemove(backup.c_str())>=0) &&
                (!exists(path) || sceIoRemove(path.c_str())>=0);
        if (success) (quick?quick_slot:slots[slot])={};
    }
}
}
