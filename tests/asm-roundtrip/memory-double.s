.text
.globl main
main:
    movabsq $0x4035800000000000, %rax
    pushq %rax
    movabsq $0x3ff8000000000000, %rax
    pushq %rax
    movsd 8(%rsp), %xmm0
    addsd 8(%rsp), %xmm0
    mulsd (%rsp), %xmm0
    cvttsd2si %xmm0, %eax
    popq %rdx
    popq %rcx
    ret
