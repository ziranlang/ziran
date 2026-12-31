.text
.global main
main:
    stp x19, x30, [sp, #-16]!
    adrp x19, words
    add x19, x19, :lo12:words
    bl transform
    ldp w0, w1, [x19, #8]
    sub w0, w0, w1
    ldp x19, x30, [sp], #16
    ret
transform:
    stp x19, x30, [sp, #-16]!
    ldpsw x2, x3, [x19], #8
    bl combine
    stp w2, w3, [x19]
    ldp x19, x30, [sp], #16
    ret
combine:
    ldp w0, w1, [x19]
    asr x2, x2, #32
    add w2, w2, w0
    eor w3, w3, w1
    ret
.data
.balign 8
words: .word -91, 27, 138, 12
