.section .text.start
.global _start
.extern user_main

_start:
    call user_main
    xorl %eax, %eax
    int $0x80
1:
    jmp 1b
