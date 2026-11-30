.section .text
.global enter_user_mode
.type enter_user_mode, @function

/* void enter_user_mode(uint32_t entry, uint32_t user_stack_top); */
enter_user_mode:
    mov 4(%esp), %eax
    mov 8(%esp), %edx

    mov $0x23, %cx
    mov %cx, %ds
    mov %cx, %es
    mov %cx, %fs
    mov %cx, %gs

    pushl $0x23
    pushl %edx
    pushfl
    popl %ecx
    orl $0x200, %ecx
    pushl %ecx
    pushl $0x1B
    pushl %eax
    iret
