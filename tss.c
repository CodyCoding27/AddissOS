#include "tss.h"

struct tss_entry {
    uint32_t prev_tss;
    uint32_t esp0;
    uint32_t ss0;
    uint32_t esp1;
    uint32_t ss1;
    uint32_t esp2;
    uint32_t ss2;
    uint32_t cr3;
    uint32_t eip;
    uint32_t eflags;
    uint32_t eax, ecx, edx, ebx;
    uint32_t esp, ebp, esi, edi;
    uint32_t es, cs, ss, ds, fs, gs;
    uint32_t ldt;
    uint16_t trap;
    uint16_t iomap_base;
} __attribute__((packed));

extern uint64_t gdt[];
extern uint32_t stack_top;

static struct tss_entry tss;

void tss_set_kernel_stack(uint32_t stack)
{
    tss.esp0 = stack;
}

void tss_init(void)
{
    uint32_t base = (uint32_t)&tss;
    uint32_t limit = sizeof(tss) - 1;

    tss.ss0 = 0x10;
    tss.esp0 = (uint32_t)&stack_top;
    tss.iomap_base = sizeof(tss);

    /* GDT entry 5, selector 0x28: available 32-bit TSS. */
    gdt[5] = ((uint64_t)(limit & 0xFFFF)) |
             ((uint64_t)(base & 0xFFFFFF) << 16) |
             ((uint64_t)0x89 << 40) |
             ((uint64_t)((limit >> 16) & 0x0F) << 48) |
             ((uint64_t)((base >> 24) & 0xFF) << 56);

    uint16_t selector = 0x28;
    __asm__ volatile ("ltr %0" : : "rm"(selector));
}
