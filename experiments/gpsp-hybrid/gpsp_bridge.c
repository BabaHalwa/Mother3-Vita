#include "gpsp_bridge.h"
#include "common.h"

void bridge_pull(uint32_t* regs, uint32_t* cpsr) {
    memcpy(regs, reg, 16 * sizeof(*reg));
    *cpsr = reg[REG_CPSR];
}

void bridge_push(const uint32_t* regs, uint32_t cpsr) {
    memcpy(reg, regs, 16 * sizeof(*reg));
    reg[REG_CPSR] = cpsr;
}

unsigned bridge_advance(int remaining) { return update_gba(remaining); }
unsigned bridge_completed_frame(unsigned result) { return completed_frame(result) != 0; }
unsigned bridge_next_budget(unsigned result) { return cycles_to_run(result); }
unsigned bridge_ticks(void) { return cpu_ticks; }
unsigned bridge_frames(void) { return frame_counter; }
unsigned bridge_wait(unsigned region, unsigned word, unsigned sequential) {
    return sequential ? ws_cyc_seq[region][word] : ws_cyc_nseq[region][word];
}

uint32_t bridge_read32(uint32_t addr) { return read_memory32(addr); }
unsigned bridge_write32(uint32_t addr, uint32_t value) { return write_memory32(addr, value); }

void bridge_start_timer(void) {
    write_memory16(0x04000100, 0xff00);
    // Set IF on overflow while IE/IME stay disabled. The fixture's native
    // dispatcher deliberately has no banked-register exception ABI.
    write_memory16(0x04000102, 0x00c0);
}

unsigned bridge_timer_pending(void) {
    return (read_memory16(0x04000202) & IRQ_TIMER0) != 0;
}
