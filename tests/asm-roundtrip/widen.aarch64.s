.text
.global main
main:
    movi v0.16b, #240
    mov w1, #64
    ins v0.b[15], w1
    uaddlv h1, v0.16b
    saddlv h2, v0.16b
    umov w0, v1.b[1]
    smov w1, v2.b[1]
    sub w0, w0, w1
    ret
