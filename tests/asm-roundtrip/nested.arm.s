.syntax unified
.text
.global main
main:
    push {r4, lr}
    mov r0, #17
    bl outer
    add r0, r0, #3
    pop {r4, pc}
outer:
    push {r0, lr}
    bl inner
    pop {r1, lr}
    add r0, r0, r1
    bx lr
inner:
    add r0, r0, r0
    bx lr
