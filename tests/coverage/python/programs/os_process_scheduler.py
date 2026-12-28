# Covers: stdlib.os.getpriority stdlib.os.sched_getscheduler stdlib.os.sched_getaffinity stdlib.os.sched_rr_get_interval stdlib.os.sched_yield
import os
import posix

pid = os.getpid()
policy = os.sched_getscheduler(0)
print(type(policy) is int, policy >= 0, policy == posix.sched_getscheduler(pid))
priority = os.getpriority(which=os.PRIO_PROCESS, who=pid)
print(type(priority) is int, -20 <= priority <= 19, priority == posix.getpriority(os.PRIO_PROCESS, 0))
interval = os.sched_rr_get_interval(0)
print(type(interval) is float, interval >= 0, interval == posix.sched_rr_get_interval(pid))
mask = os.sched_getaffinity(pid)
print(type(mask) is set, len(mask) > 0, all(type(i) is int and i >= 0 for i in mask))
print(mask == posix.sched_getaffinity(0))
mask.clear()
print(os.sched_yield(), bool(os.sched_getaffinity(0)))
for query in (os.sched_getscheduler, os.sched_rr_get_interval, os.sched_getaffinity,
              lambda pid: os.getpriority(os.PRIO_PROCESS, pid)):
    for invalid in (-1, 2**31 - 1, 2**31, 'pid'):
        try:
            print(query(invalid))
        except OSError as error:
            print(type(error).__name__, error.errno)
        except (TypeError, OverflowError) as error:
            print(type(error).__name__)
try:
    os.getpriority(99, 0)
except OSError as error:
    print(type(error).__name__, error.errno)
