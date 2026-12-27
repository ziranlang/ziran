# Covers: stdlib.time stdlib.time.altzone stdlib.time.daylight stdlib.time.timezone
# Calls: stdlib.time.ctime stdlib.time.localtime stdlib.time.mktime stdlib.time.monotonic stdlib.time.monotonic_ns stdlib.time.perf_counter stdlib.time.perf_counter_ns stdlib.time.process_time stdlib.time.process_time_ns stdlib.time.sleep stdlib.time.strftime stdlib.time.time
import time
from time import monotonic, sleep

start, used = time.perf_counter(), time.process_time()
whole = time.monotonic_ns()
sleep(0.05)
time.sleep(0)
print(time.perf_counter() - start >= 0.05, time.perf_counter() - start < 5)
print(time.process_time() - used < 2, type(time.process_time_ns()).__name__)
print(time.monotonic_ns() - whole >= 50_000_000, monotonic() > 0, type(whole).__name__)
print(type(start).__name__, type(time.time()).__name__, time.perf_counter_ns() > 0)
for wrong in (-1, "1", None):
    try:
        sleep(wrong)
    except (TypeError, ValueError) as error:
        print(type(error).__name__, error)
now = time.localtime(1_000_000_000)
print(tuple(now), now.tm_gmtoff, time.strftime("%Y-%m-%d %H:%M", now))
print(time.mktime(now), time.mktime((2026, 7, 1, 12, 0, 0, 0, 0, -1)), time.ctime(1e9))
print(time.mktime((2026, 1, 31, 24, 0, 0, 0, 0, -1)) - time.mktime((2026, 1, 31, 0, 0, 0, 0, 0, -1)))
print(time.timezone, time.altzone, time.daylight, len(time.localtime()))
