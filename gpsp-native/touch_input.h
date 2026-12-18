// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "frontend_input.h"
namespace front {
bool start_touch();
void stop_touch();
TouchEvent poll_touch(std::uint64_t now);
void reset_touch();
}
