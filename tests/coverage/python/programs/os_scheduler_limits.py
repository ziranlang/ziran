# Covers: stdlib.os.sched_get_priority_min stdlib.os.sched_get_priority_max
import os
import posix


class Policy:
    def __index__(self):
        return os.SCHED_RR


for policy in (os.SCHED_OTHER, os.SCHED_FIFO, os.SCHED_RR, os.SCHED_BATCH,
               os.SCHED_IDLE, 6, 7, False, True, Policy()):
    print(os.sched_get_priority_min(policy), os.sched_get_priority_max(policy=policy),
          posix.sched_get_priority_min(policy=policy), posix.sched_get_priority_max(policy))

for limit in (os.sched_get_priority_min, os.sched_get_priority_max):
    for invalid in (-1, 4, 8, os.SCHED_RESET_ON_FORK, 2**31, -(2**31) - 1, 2**70, 0.0, None, '1'):
        try:
            print(limit(invalid))
        except (TypeError, OverflowError, OSError) as error:
            print(type(error).__name__, str(error))
    for call in (lambda: limit(), lambda: limit(0, 1), lambda: limit(0, policy=1),
                 lambda: limit(unknown=1)):
        try:
            print(call())
        except TypeError as error:
            print(str(error))
