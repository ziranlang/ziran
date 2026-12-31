.text
.global getchar
.type getchar,%function
getchar:
    push {r4, r7}
    mov r0, #0
    mov r1, sp
    mov r2, #1
    mov r7, #3
    svc #0
    cmp r0, #1
    ldrbeq r0, [sp]
    mvnne r0, #0
    add sp, sp, #4
    pop {r7}
    bx lr
