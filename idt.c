#include "idt.h"
#include "ports.h"

extern void irq1(void);

static struct idt_entry idt[256];

static void idt_set_gate(uint8_t num, uint32_t base,
                         uint16_t sel, uint8_t flags)
{
    idt[num].base_low = base & 0xFFFF;
    idt[num].base_high = (base >> 16) & 0xFFFF;

    idt[num].sel = sel;
    idt[num].always0 = 0;
    idt[num].flags = flags;
}

static inline void lidt(void* base, uint16_t size)
{
    struct {
        uint16_t length;
        void*    base;
    } __attribute__((packed)) IDTR = { size, base };

    asm volatile("lidt %0" : : "m"(IDTR));
}

static void pic_remap(void)
{
    outb(0x20, 0x11);
    outb(0xA0, 0x11);

    outb(0x21, 0x20);   /* master IRQ0-7  -> vectors 0x20-0x27 */
    outb(0xA1, 0x28);   /* slave  IRQ8-15 -> vectors 0x28-0x2F */

    outb(0x21, 0x04);
    outb(0xA1, 0x02);

    outb(0x21, 0x01);
    outb(0xA1, 0x01);

    /* Mask everything except IRQ1 (keyboard). Unmasking IRQs that have
       no handler (like the timer) would fault the CPU as soon as sti runs. */
    outb(0x21, 0xFD);
    outb(0xA1, 0xFF);
}

void idt_init(void)
{
    for (int i = 0; i < 256; i++)
        idt_set_gate(i, 0, 0, 0);

    pic_remap();

    /* vector 33 = 0x20 + IRQ1, selector 0x08 = GRUB's code segment,
       0x8E = present, ring 0, 32-bit interrupt gate */
    idt_set_gate(33, (uint32_t)irq1, 0x08, 0x8E);

    lidt(idt, sizeof(idt) - 1);
}
