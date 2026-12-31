.syntax unified
.text
.thumb
.global main
.thumb_func
main:
    push {r4, r5, r6, lr}
    bl getchar
    mov r4, r0
    bl getchar
    mov r5, r0
    ldr r0, =0xffffff80
    ldr r1, =0x89abcdef
    mov r2, r4
    ldr r3, =0x76543210
    ldr r4, =0x6da4b827
    ldr r6, =0x7152cd93
    push {r4, r6}
    bl mix
    strd r0, r1, [sp]
    ldrb r0, [sp, r5]
    add sp, sp, #8
    pop {r4, r5, r6, pc}

.thumb_func
mix:
    push {r4, lr}
    adds r0, r0, r2
    adc r1, r1, r3
    ldrd r2, r3, [sp, #8]
    eor r0, r0, r2
    eor r1, r1, r3
    pop {r4, pc}
