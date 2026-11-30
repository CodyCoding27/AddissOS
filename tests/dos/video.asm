bits 16
org 100h
start:
    mov ah,02h
    xor bh,bh
    mov dx,050Ah
    int 10h
    mov ah,03h
    xor bh,bh
    int 10h
    cmp dh,5
    jne fail
    cmp dl,10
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
msg db 'BIOS VIDEO CURSOR PASS$'
bad db 'BIOS VIDEO CURSOR FAIL$'
