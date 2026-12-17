/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include "quick_menu.h"
#include <array>
#include <cstdint>
#include <vector>

namespace persistence {
inline constexpr unsigned rom_crc=0xe73b0f7d, bios_crc=0x81977335;
using Thumbnail=std::array<std::uint16_t,60*40>;
struct Slot {
    bool present=false;
    std::uint64_t time=0;
    Thumbnail picture{};
};
struct Job {
    quick::Action action=quick::Action::none;
    unsigned slot=0;
    bool scan=false, write_settings=false, success=false, settings_saved=false;
    quick::Settings settings;
    std::array<Slot,5> slots;
    std::vector<std::uint8_t> state;
    Thumbnail picture{};
    void run();
};
bool load_settings(quick::Settings& settings);
bool matching_state_layout(const std::vector<std::uint8_t>& input, const std::vector<std::uint8_t>& reference);
}
