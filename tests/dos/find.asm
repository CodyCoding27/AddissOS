bits 16
org 100h
start:
    mov dx,pattern
    xor cx,cx
    mov ah,4Eh
    int 21h
    jc fail
    cmp byte [es:09Eh],'T'
    jne fail
    mov ah,4Fh
    int 21h
    jnc fail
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
pattern db '*.TXT',0
msg db 'DOS FIND FIRST/NEXT PASS$'
bad db 'DOS FIND FIRST/NEXT FAIL$'
