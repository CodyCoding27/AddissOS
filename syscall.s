.section .text
.global syscall_stub
.extern syscall_handler
.extern syscall_new_eip

syscall_stub:
    pusha
    cld
    pushl 20(%esp)
    pushl 28(%esp)
    pushl 24(%esp)
    pushl 40(%esp)
    call syscall_handler
    addl $16, %esp

    /* If exec/exit selected a new process, replace the saved iret context. */
    movl syscall_new_eip, %edx
    testl %edx, %edx
    jz 1f
    movl %edx, 32(%esp)       /* saved EIP */
    movl $0x0080FFF0, 44(%esp) /* fresh user ESP */
    movl $0, syscall_new_eip
1:
    movl %eax, 28(%esp)
    popa
    iret
