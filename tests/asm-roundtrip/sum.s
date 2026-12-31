.text
.globl main
main:
    movl $7, %ecx
    xorl %eax, %eax
.Lagain:
    addl %ecx, %eax
    subl $1, %ecx
    jne .Lagain
    ret
