/* IRQ1, IRQ12, and CPU exception stubs. */
.global irq0
.global irq1
.global irq12
.extern timer_irq
.extern keyboard_handler
.extern mouse_handler

irq0:
    pusha
    cld
    call timer_irq
    mov $0x20, %al
    outb %al, $0x20
    popa
    iret

irq12:
    pusha
    cld
    call mouse_handler
    mov $0x20, %al
    outb %al, $0xA0
    outb %al, $0x20
    popa
    iret

irq1:
    pusha
    cld
    call keyboard_handler
    mov $0x20, %al
    outb %al, $0x20
    popa
    iret

.extern exception_handler

.macro ISR_NOERR n
.global isr\n
isr\n:
    pushl $0
    pushl $\n
    jmp isr_common
.endm

.macro ISR_ERR n
.global isr\n
isr\n:
    pushl $\n
    jmp isr_common
.endm

ISR_NOERR 0
ISR_NOERR 1
ISR_NOERR 2
ISR_NOERR 3
ISR_NOERR 4
ISR_NOERR 5
ISR_NOERR 6
ISR_NOERR 7
ISR_ERR   8
ISR_NOERR 9
ISR_ERR   10
ISR_ERR   11
ISR_ERR   12
ISR_ERR   13
ISR_ERR   14
ISR_NOERR 15
ISR_NOERR 16
ISR_ERR   17
ISR_NOERR 18
ISR_NOERR 19
ISR_NOERR 20
ISR_ERR   21
ISR_NOERR 22
ISR_NOERR 23
ISR_NOERR 24
ISR_NOERR 25
ISR_NOERR 26
ISR_NOERR 27
ISR_NOERR 28
ISR_ERR   29
ISR_ERR   30
ISR_NOERR 31

isr_common:
    pusha
    cld
    mov 32(%esp), %eax
    mov 36(%esp), %edx
    mov 40(%esp), %ecx
    pushl %ecx
    pushl %edx
    pushl %eax
    call exception_handler
    addl $12, %esp
    popa
    addl $8, %esp
    iret
