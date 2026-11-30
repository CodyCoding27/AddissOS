bits 16
org 100h
start:
    ; ADD flags, parity Jcc, ADC overflow, SBB carry.
    mov al,0ffh
    add al,1
    jnz fail
    jnp fail
    jnc fail
    stc
    mov al,7fh
    adc al,0
    jno fail
    mov al,0
    stc
    sbb al,0
    jnc fail
    cmp al,0ffh
    jne fail
    ; Byte shift and unsigned MUL/DIV.
    mov al,80h
    shl al,1
    jnc fail
    jnz fail
    mov al,10
    mov bl,3
    mul bl
    cmp ax,30
    jne fail
    mov ax,100
    mov bl,5
    div bl
    cmp al,20
    jne fail
    cmp ah,0
    jne fail
    ; 80186 PUSHA/POPA and immediate IMUL.
    mov ax,1111h
    mov bx,2222h
    pusha
    xor ax,ax
    xor bx,bx
    popa
    cmp ax,1111h
    jne fail
    cmp bx,2222h
    jne fail
    mov bx,7
    imul ax,bx,5
    cmp ax,35
    jne fail
    mov dx,call5msg
    mov ah,9
    call 5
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
call5msg db 'CALL5 PASS',13,10,'$'
pass db 'CPU FLAGS/ALU PASS',13,10,'$'
bad db 'CPU FLAGS/ALU FAIL',13,10,'$'
