// Included after the pinned runtime so guest return hints remain coupled to
// their actual native dispatch boundary.
#include "performance.h"

namespace vita {
namespace {

constexpr std::uintptr_t kSliceStackBudget = 256 * 1024;

} // namespace

void dispatch_slice(std::uint32_t pc) {
    const auto previous_limit = dispatch_stack_limit;
    const bool previous_return_yield = g_return_yield;
    dispatch_stack_limit = stack_pointer() - kSliceStackBudget;
    gbarecomp::runtime_set_return_yield(true);
    runtime_dispatch(pc);
    if (gbarecomp::runtime_dispatch_suspended())
        g_call_return_hostless = g_call_return_depth;
    gbarecomp::runtime_set_return_yield(previous_return_yield);
    dispatch_stack_limit = previous_limit;
}

bool suspend_slice() {
    return dispatch_stack_limit ? gbarecomp::runtime_suspend_dispatch() : true;
}

bool slow_dispatch_stack_yield() {
    if (gbarecomp::runtime_dispatch_suspended()) return true;
    static unsigned count = 0;
    if (perf.enabled) ++perf.guard_unwinds;
    ++count;
    if ((count & (count - 1u)) == 0u)
        std::fprintf(stderr, "Vita dispatch stack yield count=%u pc=0x%08x\n",
                     count, g_cpu.R[15]);
    return suspend_slice();
}

} // namespace vita
