.text
.global getchar
getchar:
    sub $16, %rsp
    xor %eax, %eax
    xor %edi, %edi
    mov %rsp, %rsi
    mov $1, %edx
    syscall
    cmp $1, %rax
    jne eof
    movzbl (%rsp), %eax
    add $16, %rsp
    ret
eof:
    mov $-1, %eax
    add $16, %rsp
    ret
