bits 16
org 100h
start:
    mov cx,8
    mov si,handles
.open:
    push cx
    mov dx,filename
    xor ax,ax
    mov ah,3Dh
    int 21h
    jc fail
    mov [si],ax
    add si,2
    pop cx
    loop .open

    mov cx,8
    mov si,handles
.close:
    push cx
    mov bx,[si]
    mov ah,3Eh
    int 21h
    jc fail
    add si,2
    pop cx
    loop .close

    mov dx,pass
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
filename db 'TESTDATA.TXT',0
pass db 'MULTI-HANDLE PASS',13,10,'$'
bad db 'MULTI-HANDLE FAIL',13,10,'$'
handles times 8 dw 0
