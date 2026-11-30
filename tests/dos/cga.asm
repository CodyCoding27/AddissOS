BITS 16
ORG 100h
start:
    mov ax,0004h
    int 10h
    mov ax,0C03h
    xor bh,bh
    xor cx,cx
    xor dx,dx
    int 10h
    mov ax,0D00h
    xor bh,bh
    xor cx,cx
    xor dx,dx
    int 10h
    cmp al,3
    jne fail
    mov dx,passmsg
    jmp print
fail:
    mov dx,failmsg
print:
    mov ah,09h
    int 21h
    mov ax,4C00h
    int 21h
passmsg db 'CGA BIOS PIXEL PASS',13,10,'$'
failmsg db 'CGA BIOS PIXEL FAIL',13,10,'$'
