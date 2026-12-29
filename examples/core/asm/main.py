from binding import assemble

obj = assemble(".globl answer\nanswer: mov $42, %eax\nret\n")
print(obj[18])
print(obj[65])
