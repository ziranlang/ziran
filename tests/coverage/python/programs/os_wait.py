# Covers: stdlib.os.WCOREDUMP stdlib.os.WEXITSTATUS stdlib.os.WIFCONTINUED stdlib.os.WIFEXITED stdlib.os.WIFSIGNALED stdlib.os.WIFSTOPPED stdlib.os.WSTOPSIG stdlib.os.WTERMSIG stdlib.os.waitstatus_to_exitcode
import os

for status in (0, 1, 9, 128, 139, 0x137f, 0xffff, -1, -2, 0xff00, 0x7fffffff, -2147483648, True):
    print(status, os.WIFEXITED(status=status), os.WEXITSTATUS(status), os.WCOREDUMP(status))
    print(os.WIFSIGNALED(status), os.WTERMSIG(status), os.WIFCONTINUED(status))
    print(os.WIFSTOPPED(status), os.WSTOPSIG(status))
    try:
        print(os.waitstatus_to_exitcode(status=status))
    except ValueError as error:
        print(str(error))


class Status:
    def __index__(self):
        return 7 << 8


for value in (Status(), 1.5, '7', None, 2147483648, -2147483649, 2**70):
    try:
        print(os.WEXITSTATUS(value))
    except (TypeError, OverflowError) as error:
        print(type(error).__name__, str(error))

try:
    os.WCOREDUMP(status=128)
except TypeError as error:
    print(str(error))
try:
    os.WTERMSIG(0, 1)
except TypeError as error:
    print(str(error))
try:
    os.WIFSIGNALED()
except TypeError as error:
    print(str(error))
