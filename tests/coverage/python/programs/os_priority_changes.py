# Covers: stdlib.os.nice stdlib.os.setpriority stdlib.os.getpriority
import os
import posix


class Increment:
    def __index__(self):
        return 1


# Only lower the priority of this short-lived process.
pid = os.getpid()
priority = os.getpriority(os.PRIO_PROCESS, 0)
print(os.nice(0) == priority, posix.nice(0) == priority)
print(os.setpriority(which=os.PRIO_PROCESS, who=pid, priority=priority))
new = os.nice(Increment())
print(type(new) is int, new == min(19, priority + 1), new == posix.getpriority(os.PRIO_PROCESS, pid))
print(posix.setpriority(os.PRIO_PROCESS, 0, min(19, new + 1)))
print(os.getpriority(os.PRIO_PROCESS, 0) == min(19, new + 1))
for args in ((99, 0, 0), (os.PRIO_PROCESS, 2**31 - 1, 0), (0, 2**31, 0), (0, 0, 1.25), (0, 0, 2**80)):
    try:
        os.setpriority(*args)
    except (OSError, OverflowError, TypeError) as exc:
        print(type(exc).__name__, str(exc))
for arg in (None, '1', 2.25, 2**31, -2**31 - 1):
    try:
        os.nice(arg)
    except (OverflowError, TypeError) as exc:
        print(type(exc).__name__, str(exc))
