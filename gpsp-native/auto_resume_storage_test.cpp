// SPDX-License-Identifier: GPL-2.0-only
// Host only: link persistence.cpp using the test's POSIX Vita I/O adapter.
#include "persistence.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <cstdio>
#include <zlib.h>
#include <cstddef>
#include <cstring>

static std::vector<char> bytes(const char* path) {
    std::ifstream f(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};
}
int main() {
    std::filesystem::create_directories("ux0:data/mother3/states");
    constexpr auto path="ux0:data/mother3/states/auto-resume.dat";
    constexpr auto backup="ux0:data/mother3/states/auto-resume.dat.bak";
    persistence::Job job;
    job.state.resize(1024*1024,0x12);
    job.battery.fill(0xab);
    job.picture[52]=0x7abc;
    job.action=quick::Action::save;
    job.slot=4; job.run(); assert(job.success); // Manual slot must remain intact.
    const auto manual=bytes("ux0:data/mother3/states/slot-5.dat");
    std::atomic<bool> enabled{true};
    job.automatic=true;
    job.automatic_enabled=&enabled;
    job.run(); assert(job.success);
    const auto first=bytes(path);
    assert(first.size()<job.state.size()); // Actually compressed on storage path.
    enabled=false; job.state[123]=0x34; job.run();
    assert(!job.success && bytes(path)==first); // Off: no periodic/exit/suspend write.
    enabled=true; job.run(); assert(job.success);
    assert(bytes(backup)==first);
    const auto expected=job.state;
    job.action=quick::Action::load;
    job.state.assign(job.state.size(),0);
    job.run();
    assert(job.success && job.state==expected && job.resume.picture[52]==0x7abc);
    assert(job.resume.present && job.resume.time);
    // Interrupted temporary writes cannot replace a complete checkpoint.
    std::ofstream(std::string(path)+".tmp")<<"partial write";
    job.run(); assert(job.success && job.state==expected);
    // Power loss between the two renames: valid backup is still recoverable.
    std::filesystem::remove(path);
    job.run(); assert(job.success && job.state[123]==0x12);
    job.battery[0]^=1;
    job.run(); assert(!job.success); // Newer/different battery save rejects stale state.
    job.battery[0]^=1;
    job.action=quick::Action::save; job.run(); assert(job.success);
    std::filesystem::remove(backup);
    auto corrupt=[&](std::streamoff offset) {
        std::fstream f(path,std::ios::in|std::ios::out|std::ios::binary);
        f.seekg(offset); char c; f.get(c); c^=0x40; f.seekp(offset); f.put(c);
    };
    const auto good=bytes(path);
    // ROM, BIOS, core, checksum, size, compressed payload and truncation.
    for (auto offset:{8,12,16,24,28,4900}) {
        corrupt(offset); job.action=quick::Action::load; job.run(); assert(!job.success);
        std::ofstream f(path,std::ios::binary|std::ios::trunc); f.write(good.data(),good.size());
    }
    std::filesystem::resize_file(path,41);
    job.run(); assert(!job.success);
    assert(bytes("ux0:data/mother3/states/slot-5.dat")==manual);
    const auto resume_bytes=bytes(path);
    job.automatic=false; job.quick=true; job.action=quick::Action::save;
    job.state=expected; job.run(); assert(job.success);
    job.action=quick::Action::load; job.state.assign(expected.size(),0); job.run();
    assert(job.success && job.state==expected);
    assert(bytes(path)==resume_bytes && bytes("ux0:data/mother3/states/slot-5.dat")==manual);
    std::filesystem::remove("ux0:data/mother3/states/quick-save.dat.bak");
    {
        std::fstream f("ux0:data/mother3/states/quick-save.dat",std::ios::in|std::ios::out|std::ios::binary);
        f.seekp(16); f.put(0); // Reject wrong core identity, leave manual/auto intact.
    }
    job.run(); assert(!job.success);
    job.quick=false;
    job.automatic=false; job.action=quick::Action::none; job.write_settings=true;
    for (unsigned mode=0;mode<3;++mode) {
        job.settings.auto_resume=mode; job.run(); assert(job.settings_saved);
        quick::Settings loaded;
        assert(persistence::load_settings(loaded) && loaded.auto_resume==mode);
    }
    // The previous v2.02 layout migrates to Ask without losing shared mappings.
    constexpr unsigned old_size=offsetof(quick::Settings,auto_resume);
    job.settings.mapping[0]=job.settings.mapping[1]=10;
    const std::uint32_t header[]{0x43334d56,1,old_size,
        static_cast<std::uint32_t>(crc32(0,reinterpret_cast<const Bytef*>(&job.settings),old_size))};
    {
        std::ofstream f("ux0:data/mother3/settings.dat",std::ios::binary|std::ios::trunc);
        f.write(reinterpret_cast<const char*>(header),sizeof header);
        f.write(reinterpret_cast<const char*>(&job.settings),old_size);
    }
    quick::Settings migrated;
    assert(persistence::load_settings(migrated) && migrated.auto_resume==1 &&
           migrated.mapping==job.settings.mapping);
    // Touch-layout preferences and all supported intervals survive restarts.
    for (unsigned i=0;i<7;++i) {
        job.settings.auto_interval=i;
        job.settings.touch.layout=i%5;
        for (unsigned layout=0;layout<5;++layout) for (unsigned zone=0;zone<6;++zone)
            job.settings.touch.bindings[layout][zone]={front::Shortcut((layout+zone)%14),front::Shortcut((layout+zone+3)%14)};
        job.run(); assert(job.settings_saved);
        assert(persistence::load_settings(migrated) && migrated.auto_interval==i &&
               !std::memcmp(&migrated.touch,&job.settings.touch,sizeof migrated.touch));
    }
    job.settings.touchscreen=0; job.settings.touch_shortcuts=1; job.run();
    assert(persistence::load_settings(migrated) && !migrated.touchscreen && migrated.touch_shortcuts);
    constexpr unsigned previous_size=offsetof(quick::Settings,auto_interval);
    const std::uint32_t previous[]{0x43334d56,1,previous_size,
        static_cast<std::uint32_t>(crc32(0,reinterpret_cast<const Bytef*>(&job.settings),previous_size))};
    {
        std::ofstream f("ux0:data/mother3/settings.dat",std::ios::binary|std::ios::trunc);
        f.write(reinterpret_cast<const char*>(previous),sizeof previous);
        f.write(reinterpret_cast<const char*>(&job.settings),previous_size);
    }
    assert(persistence::load_settings(migrated) && migrated.auto_interval==5 && migrated.touch.layout==0 &&
           migrated.touch.bindings[0][0].dual==front::Shortcut::fast_forward &&
           migrated.touch.bindings[0][1].dual==front::Shortcut::menu && migrated.mapping==job.settings.mapping);
    job.settings.auto_notifications=0; job.run();
    assert(persistence::load_settings(migrated) && !migrated.auto_notifications);
    constexpr unsigned layout_size=offsetof(quick::Settings,auto_notifications);
    const std::uint32_t layout_header[]{0x43334d56,1,layout_size,
        static_cast<std::uint32_t>(crc32(0,reinterpret_cast<const Bytef*>(&job.settings),layout_size))};
    {
        std::ofstream f("ux0:data/mother3/settings.dat",std::ios::binary|std::ios::trunc);
        f.write(reinterpret_cast<const char*>(layout_header),sizeof layout_header);
        f.write(reinterpret_cast<const char*>(&job.settings),layout_size);
    }
    assert(persistence::load_settings(migrated) && migrated.auto_notifications &&
           !std::memcmp(&migrated.touch,&job.settings.touch,sizeof migrated.touch));
    job.settings.volume=37; job.settings.shader=6;
    job.settings.touch.layout=255;
    job.settings.touch.bindings[2][3].single=front::Shortcut(255);
    const auto preserved=job.settings.mapping;
    job.run();
    bool repaired=false;
    assert(persistence::load_settings(migrated,&repaired) && repaired && migrated.valid());
    assert(migrated.volume==37 && migrated.shader==6 && migrated.mapping==preserved &&
           migrated.touch.layout==0 && migrated.touch.bindings[2][3].single==front::Shortcut::none);
    job.settings=migrated; job.run();
    assert(persistence::load_settings(migrated,&repaired) && !repaired);
    puts("Compressed checkpoint, atomic recovery, Off, stale battery, identity/CRC rejection and modes passed");
}
