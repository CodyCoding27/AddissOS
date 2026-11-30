bits 16
org 100h
start:
    mov si,source
    mov di,buffer
    mov cx,5
    rep movsb
    mov byte [buffer+5],'$'
    mov dx,buffer
    mov ah,9
    int 21h
    mov dx,pass
    mov ah,9
    int 21h
    mov ax,4c00h
    int 21h
source db 'hello'
buffer times 6 db 0
pass db 13,10,'REP MOVSB PASS',13,10,'$'
