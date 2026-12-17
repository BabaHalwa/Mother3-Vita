// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "quick_menu.h"

namespace media {
// Returns true when a skip button needs to be consumed by the frontend.
bool play_intro();
void start_menu_audio();
void update_menu_audio(const quick::Settings& settings, bool open, quick::Sound event);
bool menu_fading();
void suspend_menu_audio();
void stop_menu_audio();
}
