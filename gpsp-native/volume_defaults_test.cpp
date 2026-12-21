// SPDX-License-Identifier: GPL-2.0-only
#include "persistence.h"
#include <cassert>
#include <filesystem>
#include <cstdio>
int main(){
 const quick::Settings defaults;
 assert(defaults.volume==100&&defaults.music_volume==100&&defaults.effects_volume==100&&defaults.fast_volume==65);
 std::filesystem::create_directories("ux0:data/mother3");
 persistence::Job job;job.write_settings=true;job.settings.volume=31;job.settings.music_volume=42;job.settings.effects_volume=55;job.settings.fast_volume=23;job.run();assert(job.settings_saved);
 quick::Menu menu;assert(persistence::load_settings(menu.settings));
 assert(menu.settings.volume==31&&menu.settings.music_volume==42&&menu.settings.effects_volume==55&&menu.settings.fast_volume==23);
 assert(menu.init());menu.settings.motion=2;menu.animate(1000000);menu.open_page(quick::Page::system);menu.animate(1400000);
 for(unsigned i=0;i<5;++i)menu.input(SCE_CTRL_DOWN);menu.input(SCE_CTRL_CROSS);
 assert(menu.settings.volume==100&&menu.settings.music_volume==100&&menu.settings.effects_volume==100&&menu.settings.fast_volume==65);
 menu.shutdown();puts("New defaults, preserved saved volumes and actual Restore Defaults action passed");
}
