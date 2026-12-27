# Covers: stdlib.time.CLOCK_REALTIME stdlib.time.CLOCK_MONOTONIC stdlib.time.CLOCK_MONOTONIC_RAW stdlib.time.CLOCK_PROCESS_CPUTIME_ID stdlib.time.CLOCK_THREAD_CPUTIME_ID stdlib.time.CLOCK_BOOTTIME stdlib.time.CLOCK_TAI stdlib.time.tzname
# Calls: stdlib.time.clock_getres stdlib.time.clock_gettime stdlib.time.clock_gettime_ns stdlib.time.get_clock_info stdlib.time.thread_time stdlib.time.thread_time_ns stdlib.time.tzset
import time

for clock in (time.CLOCK_REALTIME, time.CLOCK_MONOTONIC, time.CLOCK_MONOTONIC_RAW,
              time.CLOCK_PROCESS_CPUTIME_ID, time.CLOCK_THREAD_CPUTIME_ID, time.CLOCK_BOOTTIME, time.CLOCK_TAI):
    print(clock, time.clock_getres(clock) > 0, time.clock_gettime(clock) > 0, time.clock_gettime_ns(clock) > 0)
for label in ('time', 'monotonic', 'perf_counter', 'process_time', 'thread_time'):
    info = time.get_clock_info(label)
    print(label, info.implementation, info.monotonic, info.adjustable, info.resolution > 0)
print(time.thread_time() > 0, time.thread_time_ns() > 0)
print(time.tzset(), len(time.tzname), all(isinstance(name, str) for name in time.tzname))
