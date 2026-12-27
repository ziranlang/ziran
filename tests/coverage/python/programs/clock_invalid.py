# Covers: stdlib.time
# Calls: stdlib.time.clock_settime stdlib.time.clock_settime_ns stdlib.time.pthread_getcpuclockid
import time

# Invalid argument types fail before any system clock operation.
for request in (lambda: time.clock_settime(None, 0), lambda: time.clock_settime_ns(None, 0),
                lambda: time.pthread_getcpuclockid('invalid')):
    try:
        request()
    except TypeError as error:
        print(str(error))
