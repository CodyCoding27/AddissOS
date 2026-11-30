#include <stdint.h>
#include "ports.h"

static volatile uint32_t pit_ticks;
static volatile uint32_t bios_ticks;
static volatile uint32_t bios_fraction;

void timer_init(void) {
    pit_ticks = 0;
    bios_ticks = 0;
    bios_fraction = 0;
    /* PIT channel 0: 100 Hz periodic IRQ. */
    uint16_t divisor = 11932;
    outb(0x43, 0x36);
    outb(0x40, (uint8_t)divisor);
    outb(0x40, (uint8_t)(divisor >> 8));
}
void timer_irq(void) {
    ++pit_ticks;
    bios_fraction += 182065u;
    if (bios_fraction >= 1000000u) {
        bios_fraction -= 1000000u;
        ++bios_ticks;
        if (bios_ticks >= 0x1800B0u) bios_ticks = 0;
    }
}
uint32_t timer_get_ticks(void) { return pit_ticks; }
uint32_t timer_get_bios_ticks(void) { return bios_ticks; }
void timer_set_bios_ticks(uint32_t value) { bios_ticks = value % 0x1800B0u; }
