.text
.global main
main:
    movi v0.16b, #247
    movi v1.16b, #23
    add v2.16b, v0.16b, v1.16b
    str q2, [sp, #-16]!
    ldrb w0, [sp, #13]
    add sp, sp, #16
    ret
