.global irq1

.extern keyboard_handler

/* IRQ1 (keyboard). The CPU already cleared IF for an interrupt gate
   and iret restores it, so no cli/sti is needed here. */
irq1:
	pusha
	cld                     /* C code expects the direction flag clear */
	call keyboard_handler
	mov $0x20, %al          /* end-of-interrupt to the master PIC */
	outb %al, $0x20
	popa
	iret
