# Covers: stdlib.os.pipe stdlib.os.pipe2 stdlib.os.eventfd stdlib.os.eventfd_read stdlib.os.eventfd_write stdlib.os.read stdlib.os.write stdlib.os.close stdlib.os.get_blocking stdlib.os.get_inheritable
import os

for r, w in (os.pipe(), os.pipe2(os.O_CLOEXEC | os.O_NONBLOCK)):
    print(os.get_inheritable(r), os.get_inheritable(w), os.get_blocking(r))
    if not os.get_blocking(r):
        try:
            os.read(r, 1)
        except BlockingIOError as error:
            print(error.errno)
    print(os.write(w, b'abc'), os.read(r, 2), os.close(w), os.read(r, 8), os.read(r, 1), os.close(r))
for flags in (os.EFD_CLOEXEC, os.EFD_NONBLOCK | os.EFD_SEMAPHORE):
    counter = os.eventfd(2, flags)
    print(os.get_inheritable(counter), os.get_blocking(counter), os.eventfd_write(counter, 3))
    print(os.eventfd_read(counter))
    if flags & os.EFD_SEMAPHORE:
        print([os.eventfd_read(counter) for i in range(4)])
        try:
            os.eventfd_read(counter)
        except BlockingIOError as error:
            print(error.errno)
    print(os.close(counter))
for initial in (2**31, 2**32 - 1):
    counter = os.eventfd(initial, os.EFD_NONBLOCK)
    print(os.eventfd_write(counter, 2**33), os.eventfd_read(counter))
    for value in (2**53 + 1, 2**64 - 2, -1, 2**64 - 1, 2**64):
        try:
            os.eventfd_write(counter, value)
            print(os.eventfd_read(counter))
        except (ValueError, OverflowError, OSError) as error:
            print(type(error).__name__, str(error))
    os.close(counter)
for initial in (-1, 2**32):
    try:
        os.eventfd(initial)
    except (ValueError, OverflowError) as error:
        print(type(error).__name__, str(error))
