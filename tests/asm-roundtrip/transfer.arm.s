.syntax unified
.arm
.text
.global main
main:
    push {r4, lr}
    ldr r4, =words
    bl transform
    ldrd r0, r1, [r4, #8]
    sub r0, r0, r1
    pop {r4, pc}
transform:
    push {r4, lr}
    ldmia r4!, {r2, r3}
    bl combine
    strd r2, r3, [r4]
    pop {r4, pc}
combine:
    ldmia r4, {r0, r1}
    add r2, r2, r0
    eor r3, r3, r1
    bx lr
.data
.balign 8
words: .word 91, 27, 38, 12
