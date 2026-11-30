/* Entry point. GRUB jumps here (see ENTRY in linker.ld).
   The Multiboot header itself lives in multiboot.s. */

.section .bss
.align 16
stack_bottom:
    .skip 16384
.global stack_top
stack_top:

.section .data
.align 8
/* Our own flat GDT. GRUB's selectors are not guaranteed (here its code
   segment is 0x10, not 0x08), so we install ours and use it everywhere. */
.global gdt
gdt:
    .quad 0x0000000000000000      /* 0x00 null                              */
    .quad 0x00CF9A000000FFFF      /* 0x08 kernel code, ring 0               */
    .quad 0x00CF92000000FFFF      /* 0x10 kernel data, ring 0               */
    .quad 0x00CFFA000000FFFF      /* 0x18 user code, ring 3 (selector 0x1B) */
    .quad 0x00CFF2000000FFFF      /* 0x20 user data, ring 3 (selector 0x23) */
    .quad 0x0000000000000000      /* 0x28 TSS, filled in by tss_init()      */
gdt_end:

gdt_ptr:
    .word gdt_end - gdt - 1
    .long gdt

.section .text
.global _start
.extern kernel_main

_start:
    cli
    mov %eax, %edi           /* multiboot magic (kept for kernel_main) */
    mov %ebx, %esi           /* multiboot info pointer                 */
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
    push %esi                /* kernel_main(magic, mbi) - cdecl, right to left */
    push %edi
    call kernel_main

hang:
    cli
    hlt
    jmp hang
