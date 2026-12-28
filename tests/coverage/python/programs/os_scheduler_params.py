# Covers: stdlib.os.sched_getparam stdlib.os.sched_setparam stdlib.os.sched_setscheduler
import os
import posix

# Submit only the current scheduling policy and priority to the current task.
policy = os.sched_getscheduler(0)
param = os.sched_getparam(0)
print(type(param) is os.sched_param, param == posix.sched_getparam(0), param.sched_priority == param[0])
print(os.sched_setparam(0, param), os.sched_setscheduler(0, policy, os.sched_param(param.sched_priority)))
print(os.sched_getscheduler(0) == policy, os.sched_getparam(0) == param)
for invalid in ((0,), 42, os.sched_param('invalid')):
    try:
        os.sched_setparam(0, invalid)
    except TypeError as exc:
        print(type(exc).__name__, str(exc))
for pid in (-1, 2**31 - 1, 2**31):
    try:
        os.sched_getparam(pid)
    except (OSError, OverflowError) as exc:
        print(type(exc).__name__, str(exc))
