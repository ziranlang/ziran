.text
.global main
main:
    stp x19, x30, [sp, #-16]!
    adrp x19, record
    add x19, x19, :lo12:record
    bl update
    mov w2, #1
    ldrsh w0, [x19, w2, uxtw #1]
    asr w0, w0, #1
    ldrb w1, [x19, #1]
    add w0, w0, w1
    ldrb w1, [x19, #4]
    add w0, w0, w1
    ldp x19, x30, [sp], #16
    ret
update:
    stp x19, x30, [sp, #-16]!
    bl getchar
    strb w0, [x19], #2
    ldursb w1, [x19, #-2]
    ldrsh w2, [x19]
    add w1, w1, w2
    sturh w1, [x19]
    ldp x19, x30, [sp], #16
    ret
.data
.balign 4
record: .byte 9, 83, 218, 255, 29
