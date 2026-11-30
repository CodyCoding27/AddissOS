bits 16
org 100h
start:
    push cs
    pop es
    mov bx,1000h
    mov ah,4ah
    int 21h
    jc fail
    mov bx,20h
    mov ah,48h
    int 21h
    jc fail
    mov es,ax
    mov ah,49h
    int 21h
    jc fail
    push cs
    pop es
    mov bx,9000h
    mov ah,4ah
    int 21h
    jc fail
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
pass db 'DOS MEMORY API PASS',13,10,'$'
bad db 'DOS MEMORY API FAIL',13,10,'$'
