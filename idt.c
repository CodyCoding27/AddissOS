#include "idt.h"
#include "ports.h"
#include "vga.h"
#include "timer.h"

extern void irq0(void);
extern void irq1(void);
extern void irq12(void);
extern void syscall_stub(void);
#define DECLARE_ISR(n) extern void isr##n(void)
DECLARE_ISR(0);  DECLARE_ISR(1);  DECLARE_ISR(2);  DECLARE_ISR(3);
DECLARE_ISR(4);  DECLARE_ISR(5);  DECLARE_ISR(6);  DECLARE_ISR(7);
DECLARE_ISR(8);  DECLARE_ISR(9);  DECLARE_ISR(10); DECLARE_ISR(11);
DECLARE_ISR(12); DECLARE_ISR(13); DECLARE_ISR(14); DECLARE_ISR(15);
DECLARE_ISR(16); DECLARE_ISR(17); DECLARE_ISR(18); DECLARE_ISR(19);
DECLARE_ISR(20); DECLARE_ISR(21); DECLARE_ISR(22); DECLARE_ISR(23);
DECLARE_ISR(24); DECLARE_ISR(25); DECLARE_ISR(26); DECLARE_ISR(27);
DECLARE_ISR(28); DECLARE_ISR(29); DECLARE_ISR(30); DECLARE_ISR(31);

static void (*const exception_stubs[32])(void) = {
    isr0, isr1, isr2, isr3, isr4, isr5, isr6, isr7,
    isr8, isr9, isr10, isr11, isr12, isr13, isr14, isr15,
    isr16, isr17, isr18, isr19, isr20, isr21, isr22, isr23,
    isr24, isr25, isr26, isr27, isr28, isr29, isr30, isr31
};

static struct idt_entry idt[256];

static void idt_set_gate(uint8_t num, uint32_t base,
                         uint16_t sel, uint8_t flags)
{
    idt[num].base_low = (uint16_t)(base & 0xFFFF);
    idt[num].base_high = (uint16_t)((base >> 16) & 0xFFFF);
    idt[num].sel = sel;
    idt[num].always0 = 0;
    idt[num].flags = flags;
}

static inline void lidt(void *base, uint16_t size)
{
    struct {
        uint16_t length;
        uint32_t base;
    } __attribute__((packed)) idtr = { size, (uint32_t)base };

    __asm__ volatile ("lidt %0" : : "m"(idtr));
}

static void pic_remap(void)
{
    outb(0x20, 0x11);
    outb(0xA0, 0x11);
    outb(0x21, 0x20);
    outb(0xA1, 0x28);
    outb(0x21, 0x04);
    outb(0xA1, 0x02);
    outb(0x21, 0x01);
    outb(0xA1, 0x01);

    /* Keep every IRQ masked except the keyboard until a handler exists. */
    outb(0x21, 0xFC);
    outb(0xA1, 0xFF);
}

static void print_hex(uint32_t value)
{
    static const char digits[] = "0123456789ABCDEF";
    for (int shift = 28; shift >= 0; shift -= 4)
        vga_put(digits[(value >> shift) & 0xF]);
}

void exception_handler(uint32_t vector, uint32_t error, uint32_t eip)
{
    __asm__ volatile ("cli");
    vga_setcolor(0x4F);
    vga_print("\n\n*** KERNEL EXCEPTION ***\nVector: 0x");
    print_hex(vector);
    vga_print("\nError:  0x");
    print_hex(error);
    vga_print("\nEIP:    0x");
    print_hex(eip);
    vga_print("\nSystem halted.\n");
    for (;;)
        __asm__ volatile ("hlt");
}

void idt_init(void)
{
    for (int i = 0; i < 256; ++i)
        idt_set_gate((uint8_t)i, 0, 0, 0);

    for (uint32_t i = 0; i < 32; ++i)
        idt_set_gate((uint8_t)i, (uint32_t)exception_stubs[i], 0x08, 0x8E);

    idt_set_gate(32, (uint32_t)irq0, 0x08, 0x8E);
    idt_set_gate(33, (uint32_t)irq1, 0x08, 0x8E);
    idt_set_gate(44, (uint32_t)irq12, 0x08, 0x8E);
    idt_set_gate(128, (uint32_t)syscall_stub, 0x08, 0xEE);
    pic_remap();
    lidt(idt, sizeof(idt) - 1);
    timer_init();
}
