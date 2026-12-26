import time

for clock in (
    time.CLOCK_REALTIME,
    time.CLOCK_MONOTONIC,
    time.CLOCK_PROCESS_CPUTIME_ID,
    time.CLOCK_THREAD_CPUTIME_ID,
    time.CLOCK_MONOTONIC_RAW,
    time.CLOCK_BOOTTIME,
    time.CLOCK_TAI,
):
    before = time.clock_gettime_ns(clock)
    reading = time.clock_gettime(clock)
    after = time.clock_gettime_ns(clock)
    print(clock, time.clock_getres(clock) > 0, type(before).__name__, type(reading).__name__)
    print(0 <= before <= after, before / 1e9 <= reading <= after / 1e9)

for name in ('time', 'monotonic', 'perf_counter', 'process_time', 'thread_time'):
    info = time.get_clock_info(name)
    print(info.implementation, info.monotonic, info.adjustable, info.resolution > 0)
try:
    time.get_clock_info('unknown')
except ValueError as error:
    print(error)

start = time.thread_time_ns()
used = time.thread_time()
print(type(start).__name__, type(used).__name__, start / 1e9 <= used <= time.thread_time_ns() / 1e9)
print(time.tzset(), time.tzname, type(time.tzname).__name__)

# Never pass a real clock to a setter, or an untrusted pthread pointer to libc.
for setter in (time.clock_settime, time.clock_settime_ns):
    try:
        setter(2147483647, 0)
    except OSError as error:
        print(type(error).__name__, error.errno, error.strerror)
try:
    time.pthread_getcpuclockid(None)
except TypeError as error:
    print(error)
