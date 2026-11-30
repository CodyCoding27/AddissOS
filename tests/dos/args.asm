bits 16
org 100h
start:
    cmp byte [80h],11
    jne fail
    cmp byte [81h],' '
    jne fail
    cmp byte [82h],'a'
    jne fail
    cmp byte [87h],' '
    jne fail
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
pass db 'PSP COMMAND TAIL PASS',13,10,'$'
bad db 'PSP COMMAND TAIL FAIL',13,10,'$'
