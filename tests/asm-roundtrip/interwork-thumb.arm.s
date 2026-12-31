.syntax unified
.text
.thumb
.global main
.thumb_func
main:
    push {r4, lr}
    bl getchar
    ldr r4, =arm_step
    blx r4
    adds r0, #17
    pop {r4, pc}

.arm
.balign 4
arm_step:
    push {r4, lr}
    eor r0, r0, #165
    blx thumb_step
    add r0, r0, #3
    pop {r4, pc}

.thumb
.thumb_func
thumb_step:
    add r0, r0, r0, lsl #1
    bx lr
