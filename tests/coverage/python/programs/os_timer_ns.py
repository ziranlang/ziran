# Covers: stdlib.os.timerfd_create stdlib.os.timerfd_gettime_ns stdlib.os.timerfd_settime_ns stdlib.os.TFD_NONBLOCK stdlib.os.TFD_CLOEXEC stdlib.os.TFD_TIMER_ABSTIME
import os
import time

for clock in (time.CLOCK_REALTIME, time.CLOCK_MONOTONIC):
    fd = os.timerfd_create(clock, flags=os.TFD_NONBLOCK | os.TFD_CLOEXEC)
    print(os.get_inheritable(fd), os.get_blocking(fd), os.timerfd_gettime_ns(fd))
    print(os.timerfd_settime_ns(fd, initial=60000000000, interval=9876543210))
    other = os.dup(fd)
    delay, interval = os.timerfd_gettime_ns(other)
    print(0 < delay <= 60000000000, interval)
    delay, interval = os.timerfd_settime_ns(fd, flags=os.TFD_TIMER_ABSTIME, initial=1)
    print(0 < delay <= 60000000000, interval, os.read(other, 8))
    print(os.timerfd_gettime_ns(fd), os.timerfd_settime_ns(other, interval=13579))
    print(os.timerfd_gettime_ns(fd), os.timerfd_settime_ns(fd))
    for operation in (lambda: os.timerfd_settime_ns(fd, initial=-1),
                      lambda: os.timerfd_settime_ns(fd, flags=4),
                      lambda: os.timerfd_create(-1), lambda: os.read(fd, 8)):
        try:
            operation()
        except OSError as error:
            print(type(error).__name__, error.errno)
    os.close(other)
    os.close(fd)
