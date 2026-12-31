.text
.global main
main:
    mov w1, #-125
    scvtf d0, w1
    fmov d1, #4.0
    fdiv d2, d0, d1
    fabs d3, d2
    fcvtzu w0, d3
    ret
