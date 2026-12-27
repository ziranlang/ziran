# Covers: stdlib.os.urandom stdlib.os.getrandom
import os

for n in (0, 1, 15, 16, 17, 128):
    for data in (os.urandom(n), os.getrandom(n), os.getrandom(size=n, flags=os.GRND_NONBLOCK)):
        print(type(data).__name__, len(data), n < 16 or len(set(data)) > 1)
print(os.urandom(32) != os.urandom(32), os.getrandom(32) != os.getrandom(32))
for op in (lambda: os.urandom(-1), lambda: os.getrandom(-1), lambda: os.getrandom(10, 32)):
    try:
        op()
    except (ValueError, OSError) as error:
        print(type(error).__name__, str(error))
