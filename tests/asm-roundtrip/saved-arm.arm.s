.syntax unified
.text
.arm
.global main
main:
    push {r4, r8-r11, lr}
    bl getchar
    mov r8, r0
    mov r9, #19
    mov r10, #47
    mov r11, #83
    ldr r4, =thumb_probe
    blx thumb_probe
    add r9, r9, r0, lsl #3
    mov r0, r8
    blx r4
    add r10, r10, r0, lsl #5
    add r0, r8, r9
    sub r0, r0, r10
    eor r0, r0, r11
    pop {r4, r8-r11, pc}

.thumb
.thumb_func
thumb_probe:
    push {r4, r8-r11, lr}
    and r4, lr, #1
    mov r8, #3
    mov r9, #5
    mov r10, #7
    mov r11, #11
    cmp r0, #127
    bhi above
    beq equal
    add r0, r4, r8
    b done
equal:
    add r0, r4, r9
    b done
above:
    add r0, r4, r10
done:
    add r0, r0, r11
    pop {r4, r8-r11, pc}
