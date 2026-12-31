.syntax unified
.text
.thumb
.global main
.thumb_func
main:
    push {r4, r8-r11, lr}
    bl getchar
    sxtb r8, r0
    mov r9, #37
    mov r10, #71
    mov r11, #109
    ldr r4, =arm_probe
    blx r4
    add r10, r10, r0, lsl #2
    @ Keep the two BLX instruction indices opposite in parity.
    nop
    blx arm_probe
    add r11, r11, r0, lsl #5
    eor r0, r8, r9
    add r0, r0, r10
    sub r0, r0, r11
    pop {r4, r8-r11, pc}

.arm
.balign 4
arm_probe:
    stmdb sp!, {r4, r8-r11, lr}
    and r4, lr, #1
    mov r10, #13
    mov r11, #17
    mov r9, #23
    cmp r8, #-1
    blt negative
    bgt positive
    add r0, r4, r9
    b done
negative:
    add r0, r4, r10
    b done
positive:
    add r0, r4, r11
done:
    mov r8, #91
    ldmia sp!, {r4, r8-r11, pc}
