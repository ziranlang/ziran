.text
.global main
main:
    stp x29, x30, [sp, #-16]!
    mov w0, #8
    bl outer
    add w0, w0, #5
    ldp x29, x30, [sp], #16
    ret
outer:
    stp x0, x30, [sp, #-16]!
    bl square
    ldp x1, x30, [sp], #16
    sub w0, w0, w1
    ret
square:
    mul w0, w0, w0
    ret
