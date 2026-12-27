# Covers: stdlib.os.timerfd_create stdlib.os.timerfd_gettime stdlib.os.timerfd_gettime_ns stdlib.os.timerfd_settime stdlib.os.timerfd_settime_ns stdlib.os.TFD_TIMER_ABSTIME stdlib.os.TFD_NONBLOCK stdlib.os.TFD_CLOEXEC
import os
import time

for clock in (time.CLOCK_MONOTONIC, time.CLOCK_REALTIME):
    fd = os.timerfd_create(clock, flags=os.TFD_NONBLOCK | os.TFD_CLOEXEC)
    print(os.get_inheritable(fd), os.get_blocking(fd), os.timerfd_gettime(fd))
    print(os.timerfd_settime(fd, initial=60.0, interval=2.5))
    delay, interval = os.timerfd_gettime_ns(fd)
    print(0 < delay <= 60000000000, interval)
    delay, interval = os.timerfd_settime_ns(fd, flags=os.TFD_TIMER_ABSTIME, initial=1)
    print(0 < delay <= 60000000000, interval, os.read(fd, 8))
    print(os.timerfd_gettime_ns(fd), os.timerfd_settime_ns(fd, interval=13579))
    print(os.timerfd_gettime_ns(fd), os.timerfd_settime(fd))
    try:
        os.read(fd, 8)
    except BlockingIOError as error:
        print(error.errno)
    for operation in (lambda: os.timerfd_settime_ns(fd, initial=-1),
                      lambda: os.timerfd_settime(fd, flags=4),
                      lambda: os.timerfd_create(-1)):
        try:
            operation()
        except OSError as error:
            print(type(error).__name__, error.errno)
    os.close(fd)
