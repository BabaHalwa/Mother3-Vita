// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "frontend_input.h"
#include "touch_shortcuts.h"
namespace front {
bool start_touch();
void stop_touch();
TouchEvent poll_touch(std::uint64_t now);
void reset_touch();
TouchTrigger gameplay_shortcut(const TouchEvent& event,const TouchConfig& config,std::uint64_t now);
}
