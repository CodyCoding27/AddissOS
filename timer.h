#ifndef ADDISSOS_TIMER_H
#define ADDISSOS_TIMER_H
#include <stdint.h>
void timer_init(void);
void timer_irq(void);
uint32_t timer_get_ticks(void);
uint32_t timer_get_bios_ticks(void);
void timer_set_bios_ticks(uint32_t value);
#endif
