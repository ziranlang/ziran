.syntax unified
.text
.arm
.global main
main:
    push {r4, lr}
    bl getchar
    ldr r4, =thumb_step
    blx r4
    eor r0, r0, #91
    pop {r4, pc}

.thumb
.thumb_func
thumb_step:
    push {r4, lr}
    adds r0, #13
    blx arm_step
    subs r0, #7
    pop {r4, pc}

.arm
.balign 4
arm_step:
    add r0, r0, r0, lsl #2
    bx lr
