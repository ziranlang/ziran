.text
.global main
main:
    mov r0, #0
    mov r1, #9
again:
    add r0, r0, r1
    subs r1, r1, #1
    bne again
    bx lr
