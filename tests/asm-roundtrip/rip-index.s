.text
.globl main
main:
    subq $8, %rsp
    call getchar
    addq $8, %rsp
    andl $3, %eax
    leaq values(%rip), %rdx
    movss (%rdx,%rax,4), %xmm0
    mulss factor(%rip), %xmm0
    cvttss2si %xmm0, %eax
    ret
.section .rodata
.balign 16
values: .long 0x3fc00000, 0x40300000, 0x41080000, 0x418c0000
factor: .long 0x40800000
