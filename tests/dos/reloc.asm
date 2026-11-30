bits 16
org 0
start:
    mov ax,[cs:reloc_word]
    cmp ax,1010h
    jne fail
    push cs
    pop ds
    mov dx,pass
    mov ah,9
    int 21h
    mov ax,4c00h
    int 21h
fail:
    mov dx,bad
    mov ah,9
    int 21h
    mov ax,4c01h
    int 21h
reloc_word dw 0
pass db 'MZ RELOCATION PASS',13,10,'$'
bad db 'MZ RELOCATION FAIL',13,10,'$'
