.text
.global getchar
getchar:
    sub sp, sp, #16
    mov x0, #0
    mov x1, sp
    mov x2, #1
    mov x8, #63
    svc #0
    cmp x0, #1
    b.ne eof
    ldrb w0, [sp]
    add sp, sp, #16
    ret
eof:
    mov w0, #-1
    add sp, sp, #16
    ret
