.text
.global main
main:
    sub sp, sp, #32
    stp x19, x30, [sp, #16]
    bl getchar
    mov w19, w0
    bl getchar
    mov w1, w19
    mov w19, w0
    mov x0, #-128
    mov x2, #3
    mov x3, #5
    mov x4, #7
    mov x5, #11
    mov x6, #13
    mov x7, #17
    mov x8, #23
    mov x9, #29
    stp x8, x9, [sp]
    bl mix
    str x0, [sp]
    ldrb w0, [sp, w19, uxtw]
    ldp x19, x30, [sp, #16]
    add sp, sp, #32
    ret
mix:
    stp x29, x30, [sp, #-16]!
    ldp x8, x9, [sp, #16]
    adds x0, x0, x1
    adc x1, x8, x9
    eor x0, x0, x1, lsl #32
    add x2, x2, x3
    add x4, x4, x5
    add x6, x6, x7
    eor x0, x0, x2, lsl #8
    eor x0, x0, x4, lsl #16
    eor x0, x0, x6, lsl #24
    ldp x29, x30, [sp], #16
    ret
