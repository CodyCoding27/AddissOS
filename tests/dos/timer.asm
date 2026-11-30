bits 16
org 100h
start:
    mov cx,0
    mov dx,1234h
    mov ah,01h
    int 1Ah
    mov ah,00h
    int 1Ah
    cmp dx,1234h
    jne fail
    mov dx,msg
    mov ah,09h
    int 21h
    mov ax,4C00h
    int 21h
fail:
    mov dx,bad
    mov ah,09h
    int 21h
    mov ax,4C01h
    int 21h
msg db 'BIOS TIMER PASS$'
bad db 'BIOS TIMER FAIL$'
