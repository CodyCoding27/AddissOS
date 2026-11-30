bits 16
org 100h
start:
    mov dx,handler
    mov ax,2560h
    int 21h
    mov ax,3560h
    int 21h
    cmp bx,handler
    jne fail
    int 60h
    cmp ax,1234h
    jne fail
    mov dx,pass
    mov ah,9
    int 21h
    mov ax,4c00h
    int 21h
handler:
    mov ax,1234h
    iret
fail:
    mov dx,bad
    mov ah,9
    int 21h
    mov ax,4c01h
    int 21h
pass db 'INT VECTOR PASS',13,10,'$'
bad db 'INT VECTOR FAIL',13,10,'$'
