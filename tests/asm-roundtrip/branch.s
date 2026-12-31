.text
.globl main
main:
    subq $8, %rsp
    call getchar
    addq $8, %rsp
    cmpl $65, %eax
    jl below
    je equal
    subl $10, %eax
    ret
below:
    addl $7, %eax
    ret
equal:
    movl $91, %eax
    ret
