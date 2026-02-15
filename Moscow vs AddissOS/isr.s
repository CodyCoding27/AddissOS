.global irq1
.global isr_default

.extern keyboard_handler

irq1:
	cli
	pusha
	
	
	call keyboard_handler
	
	
	mov $0x20, %al
	outb %al, $0x20
	
	
	popa
	sti
	iret

isr_default:
	cli
.hang:
	hlt
	jmp .hang
