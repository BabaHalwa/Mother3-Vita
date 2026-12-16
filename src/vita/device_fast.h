#pragma once

#include <cstdint>
#include <cstring>

namespace vita {

// IE, IF and IME are backed by the same live MMIO bytes used by GbaIo.
inline bool irq_pending(const std::uint8_t* io) {
    return (io[0x208] & 1u) && ((io[0x200] & io[0x202]) || (io[0x201] & io[0x203]));
}

template<class Value, class Bus>
inline bool read_work_ram(Bus* bus, std::uint32_t addr, Value& value) {
    if (!bus) return false;
    const unsigned region = addr >> 24;
    if (region != 2 && region != 3) return false;
    const unsigned mask = region == 2 ? 0x3ffffu : 0x7fffu;
    const unsigned offset = addr & mask;
    if (offset > mask + 1 - sizeof(Value)) return false;
    const auto* ram = region == 2 ? bus->ewram_ptr() : bus->iwram_ptr();
    std::memcpy(&value, ram + offset, sizeof(Value));
    return true;
}

} // namespace vita
