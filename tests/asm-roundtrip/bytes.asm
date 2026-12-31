bits 64
section .text
global main
main:
    push 0
    mov word [rsp+3], 0x3721
    movzx eax, byte [rsp+4]
    pop rdx
    ret
