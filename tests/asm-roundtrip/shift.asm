bits 64
section .text
global main
main:
    mov eax, 13
    shl eax, 3
    xor eax, 35
    ret
