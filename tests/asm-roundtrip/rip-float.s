.text
.globl main
main:
    pushq $0
    movss value(%rip), %xmm0
    mulss half(%rip), %xmm0
    movss %xmm0, 3(%rsp)
    addss 3(%rsp), %xmm0
    addss half(%rip), %xmm0
    cvttss2si %xmm0, %eax
    popq %rdx
    ret
.section .rodata
value: .long 0x42160000
half: .long 0x3f000000
