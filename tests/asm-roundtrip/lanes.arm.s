.syntax unified
.fpu neon
.text
.global main
main:
    vmov.i8 q1, #240
    vmov.i8 q2, #33
    vadd.i8 q3, q1, q2
    vmov.u8 r0, d7[6]
    bx lr
