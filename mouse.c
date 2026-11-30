#include <stdint.h>
#include "mouse.h"
#include "ports.h"

static volatile int32_t mouse_x=400, mouse_y=300;
static volatile uint32_t mouse_buttons=0;
static uint8_t packet[3];
static uint8_t packet_index=0;

static int wait_input_clear(void) {
    for (uint32_t i=0;i<100000u;i++) if (!(inb(0x64)&2u)) return 1;
    return 0;
}
static int wait_output_full(void) {
    for (uint32_t i=0;i<100000u;i++) if (inb(0x64)&1u) return 1;
    return 0;
}
static int mouse_command(uint8_t value) {
    if (!wait_input_clear()) return 0;
    outb(0x64,0xD4);
    if (!wait_input_clear()) return 0;
    outb(0x60,value);
    if (!wait_output_full()) return 0;
    return inb(0x60)==0xFA;
}
void mouse_init(void) {
    /* Enable the auxiliary PS/2 port and its IRQ12 line. */
    if (!wait_input_clear()) return;
    outb(0x64,0xA8);
    if (!wait_input_clear()) return;
    outb(0x64,0x20);
    if (!wait_output_full()) return;
    uint8_t config=inb(0x60);
    config|=0x02u;
    config&=(uint8_t)~0x20u;
    if (!wait_input_clear()) return;
    outb(0x64,0x60);
    if (!wait_input_clear()) return;
    outb(0x60,config);
    if (!mouse_command(0xF6)) return;
    if (!mouse_command(0xF4)) return;
    /* IRQ1 + cascade IRQ2 enabled; IRQ12 (slave IRQ4) enabled. */
    uint8_t master=inb(0x21), slave=inb(0xA1);
    outb(0x21,(uint8_t)(master & (uint8_t)~0x04u));
    outb(0xA1,(uint8_t)(slave & (uint8_t)~0x10u));
}
void mouse_handler(void) {
    uint8_t b=inb(0x60);
    if (packet_index==0 && !(b&0x08u)) return;
    packet[packet_index++]=b;
    if (packet_index<3) return;
    packet_index=0;
    int dx=(int8_t)packet[1];
    int dy=(int8_t)packet[2];
    int32_t nx=mouse_x+dx, ny=mouse_y-dy;
    if (nx<0) nx=0;
    if (nx>799) nx=799;
    if (ny<0) ny=0;
    if (ny>599) ny=599;
    mouse_x=nx; mouse_y=ny;
    mouse_buttons=packet[0]&7u;
}
void mouse_get_state(struct mouse_state *out) {
    if (!out) return;
    __asm__ volatile("cli");
    out->x=mouse_x; out->y=mouse_y; out->buttons=mouse_buttons;
    __asm__ volatile("sti");
}
