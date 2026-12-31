bits 64
section .text
global main
main:
    push 19
    call outer
    pop rdx
    add eax, edx
    ret
outer:
    mov eax, [rsp+8]
    push rax
    call twice
    pop rdx
    sub eax, 3
    ret
twice:
    add eax, eax
    ret
