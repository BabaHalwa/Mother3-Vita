#pragma once

#include "runtime_arm.h"
#include "runtime_context.h"

#include <cstdint>
#include <cstdio>

namespace vita::modern {

inline std::uintptr_t stack_limit = 0;
inline bool stack_yield = false;

inline std::uintptr_t stack_pointer() {
    std::uintptr_t sp;
    asm volatile("mov %0, sp" : "=r"(sp));
    return sp;
}

inline bool should_unwind_stack() {
    if (!stack_limit) return false;
    if (stack_yield) return gbarecomp::runtime_dispatch_suspended();
    if (stack_pointer() > stack_limit) return false;

    stack_yield = true;
    static unsigned yields;
    ++yields;
    if ((yields & (yields - 1u)) == 0u) {
        std::fprintf(stderr, "[modern-hle] stack_unwinds=%u pc=%08x\n", yields, g_cpu.R[15]);
        std::fflush(stderr);
    }
    return gbarecomp::runtime_suspend_dispatch();
}

class DispatchBoundary {
public:
    DispatchBoundary() {
        stack_limit = stack_pointer() - 256u * 1024u;
        gbarecomp::runtime_set_return_yield(true);
    }
    ~DispatchBoundary() {
        if (gbarecomp::runtime_dispatch_suspended()) {
            // Guest returns survive suspension as continuations without live host frames.
            runtime_call_stack_restore(runtime_call_stack_data(), runtime_call_stack_depth());
        }
        gbarecomp::runtime_set_return_yield(false);
        stack_yield = false;
        stack_limit = 0;
    }
};

} // namespace vita::modern
