.text
.globl main
main:
    pushq $0
    movsd value(%rip), %xmm0
    movsd %xmm0, (%rsp)
    addsd (%rsp), %xmm0
    mulsd scale(%rip), %xmm0
    cvttsd2si %xmm0, %eax
    popq %rdx
    ret
.section .rodata
value: .quad 0x4035800000000000
scale: .quad 0x3ff8000000000000
