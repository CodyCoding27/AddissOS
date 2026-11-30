bits 16
org 100h
start:
    mov cx,0
    mov dx,1234h
    mov ah,01h
    int 1Ah
    mov ax,40h
    mov es,ax
    mov ax,[es:006Ch]
    cmp ax,1234h
    jne fail
    mov ax,[es:006Eh]
    test ax,ax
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
msg db 'BIOS DATA AREA CLOCK PASS$'
bad db 'BIOS DATA AREA CLOCK FAIL$'
