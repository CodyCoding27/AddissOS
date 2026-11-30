bits 16
org 100h
start:
    mov dx,filename
    mov ax,3d00h
    int 21h
    jc fail
    mov bx,ax
    mov dx,buffer
    mov cx,5
    mov ah,3fh
    int 21h
    jc fail_close
    cmp ax,5
    jne fail_close
    mov byte [buffer+5],'$'
    mov dx,buffer
    mov ah,9
    int 21h
    mov bx,5
    mov ah,3eh
    int 21h
    mov dx,pass
    mov ah,9
    int 21h
    mov ax,4c00h
    int 21h
fail_close:
    mov bx,5
    mov ah,3eh
    int 21h
fail:
    mov dx,bad
    mov ah,9
    int 21h
    mov ax,4c01h
    int 21h
filename db 'TESTDATA.TXT',0
buffer times 6 db 0
pass db 13,10,'DOS FILE API PASS',13,10,'$'
bad db 'DOS FILE API FAIL',13,10,'$'
