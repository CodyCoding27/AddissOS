#include "vga.h"
#include "keyboard.h"
#include "idt.h"

void kernel_main(void)
{
    vga_clear();

    vga_print("AddissOS DOS Mode\n> ");

    idt_init();

//    asm volatile("sti");

    while(1);
}
