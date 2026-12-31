.text
.global main
main:
    movi v0.16b, #194
    saddlp v1.8h, v0.16b
    uadalp v1.8h, v0.16b
    uaddlv s2, v1.8h
    umov w0, v2.b[1]
    umov w1, v2.b[0]
    add w0, w0, w1
    ret
