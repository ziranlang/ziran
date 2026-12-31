.text
.global main
main:
    mov w0, #0
    mov w1, #11
again:
    add w0, w0, w1
    subs w1, w1, #1
    b.ne again
    ret
