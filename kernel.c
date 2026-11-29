#include "vga.h"
#include "keyboard.h"
#include "idt.h"
#include "shell.h"

void kernel_main(void)
{
    vga_clear();

    vga_print("AddissOS DOS v0.1\n");
    vga_print("Type 'help' for a list of commands.\n\n");

    idt_init();

    /* IDT is loaded and only the keyboard IRQ is unmasked: safe to enable interrupts */
    asm volatile("sti");

    shell_run();   /* never returns */

    for (;;)
        asm volatile("hlt");
}
