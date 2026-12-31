.text
.globl main
main:
    pushq $37
    pushq $11
    movdqu (%rsp), %xmm0
    paddq %xmm0, %xmm0
    movdqu %xmm0, (%rsp)
    popq %rax
    popq %rdx
    addl %edx, %eax
    ret
