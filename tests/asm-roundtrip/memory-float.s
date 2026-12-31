.text
.globl main
main:
    pushq $0x42160000
    pushq $0x3f000000
    movss 8(%rsp), %xmm0
    mulss (%rsp), %xmm0
    movss %xmm0, 5(%rsp)
    addss 5(%rsp), %xmm0
    addss (%rsp), %xmm0
    cvttss2si %xmm0, %eax
    popq %rdx
    popq %rcx
    ret
