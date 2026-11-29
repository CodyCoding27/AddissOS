/* Entry point. GRUB jumps here (see ENTRY in linker.ld).
   The Multiboot header itself lives in multiboot.s. */

.section .bss
.align 16
stack_bottom:
    .skip 16384
stack_top:

.section .data
.align 8
/* Our own flat GDT. GRUB's selectors are not guaranteed (here its code
   segment is 0x10, not 0x08), so we install ours and use it everywhere. */
gdt:
    .quad 0x0000000000000000      /* 0x00 null            */
    .quad 0x00CF9A000000FFFF      /* 0x08 code, 4GB, ring 0 */
    .quad 0x00CF92000000FFFF      /* 0x10 data, 4GB, ring 0 */
gdt_end:

gdt_ptr:
    .word gdt_end - gdt - 1
    .long gdt

.section .text
.global _start
.extern kernel_main

_start:
    cli
    lgdt gdt_ptr
    ljmp $0x08, $reload_cs   /* far jump reloads CS with our code segment */

reload_cs:
    mov $0x10, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %fs
    mov %ax, %gs
    mov %ax, %ss
    mov $stack_top, %esp     /* GRUB leaves ESP undefined: set our own stack */
    xor %ebp, %ebp
    call kernel_main

hang:
    cli
    hlt
    jmp hang
