bits 16
org 100h
start:
    mov dx,filename
    xor ax,ax
    mov ah,3Dh
    int 21h
    jc fail
    mov bx,ax
    mov ax,4202h
    mov cx,0
    mov dx,10
    int 21h
    jc fail
    mov dx,buffer
    mov cx,5
    mov ah,3Fh
    int 21h
    jc fail
    or ax,ax
    jnz fail
    mov ah,3Eh
    int 21h
    jc fail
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
pass db 'EOF SEEK PASS',13,10,'$'
bad db 'EOF SEEK FAIL',13,10,'$'
buffer times 8 db 0
