#pragma once

#include <cstdint>

namespace vita {

void dispatch_slice(std::uint32_t pc);
bool suspend_slice();
bool slow_dispatch_stack_yield();
inline std::uintptr_t dispatch_stack_limit = 0;
inline bool g_dispatch_suspended = false;

inline std::uintptr_t stack_pointer() {
    std::uintptr_t sp;
    asm volatile("mov %0, sp" : "=r"(sp));
    return sp;
}

inline bool dispatch_stack_yield() {
    const auto limit = dispatch_stack_limit;
    return limit && (g_dispatch_suspended || stack_pointer() <= limit) &&
           slow_dispatch_stack_yield();
}

} // namespace vita
