.syntax unified
.arm
.text
.global main
main:
    push {r4, lr}
    ldr r4, =record
    bl update
    ldrsh r0, [r4, #2]
    asr r0, r0, #1
    ldrb r1, [r4, #1]
    add r0, r0, r1
    ldrb r1, [r4, #4]
    add r0, r0, r1
    pop {r4, pc}
update:
    push {r4, lr}
    bl getchar
    strb r0, [r4], #2
    ldrsb r1, [r4, #-2]
    ldrsh r2, [r4]
    add r1, r1, r2
    strh r1, [r4]
    pop {r4, pc}
.data
.balign 4
record: .byte 9, 83, 218, 255, 29
