.syntax unified
.fpu neon
.text
.global main
main:
    mov r1, #79
    vmov s0, r1
    vcvt.f32.s32 s0, s0
    vmov.f32 s1, #2.0
    vdiv.f32 s2, s0, s1
    vcvt.s32.f32 s3, s2
    vmov r0, s3
    bx lr
