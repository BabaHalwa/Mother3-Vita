#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void bridge_pull(uint32_t* regs, uint32_t* cpsr);
void bridge_push(const uint32_t* regs, uint32_t cpsr);
unsigned bridge_advance(int remaining);
unsigned bridge_completed_frame(unsigned result);
unsigned bridge_next_budget(unsigned result);
unsigned bridge_ticks(void);
unsigned bridge_frames(void);
unsigned bridge_wait(unsigned region, unsigned word, unsigned sequential);
uint32_t bridge_read32(uint32_t addr);
unsigned bridge_write32(uint32_t addr, uint32_t value);
void bridge_start_timer(void);
unsigned bridge_timer_pending(void);

#ifdef __cplusplus
}
#endif
