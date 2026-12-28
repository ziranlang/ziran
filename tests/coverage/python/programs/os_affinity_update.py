# Covers: stdlib.os.sched_setaffinity
import os
import posix

# Keep this process inside the exact mask assigned by its caller.
mask = os.sched_getaffinity(0)
print(os.sched_setaffinity(0, mask), os.sched_getaffinity(0) == mask)
print(posix.sched_setaffinity(0, (cpu for cpu in sorted(mask))), os.sched_getaffinity(0) == mask)
for invalid in ([-1], ['cpu'], [1.25], []):
    try:
        os.sched_setaffinity(0, invalid)
    except (OSError, TypeError, ValueError) as exc:
        print(type(exc).__name__, str(exc))
print(os.sched_getaffinity(0) == mask)
