# Covers: stdlib.resource
import os
import resource as r

for key in (r.RLIMIT_CPU, r.RLIMIT_FSIZE, r.RLIMIT_DATA, r.RLIMIT_STACK, r.RLIMIT_CORE,
            r.RLIMIT_RSS, r.RLIMIT_NPROC, r.RLIMIT_NOFILE, r.RLIMIT_MEMLOCK, r.RLIMIT_AS,
            r.RLIMIT_SIGPENDING, r.RLIMIT_MSGQUEUE, r.RLIMIT_NICE, r.RLIMIT_RTPRIO, r.RLIMIT_RTTIME):
    limits = r.getrlimit(key)
    print(key, len(limits), type(limits) is tuple, all(type(n) is int for n in limits),
          limits == r.prlimit(0, key) == r.prlimit(os.getpid(), key, None))
key = r.RLIMIT_OFILE
saved = r.getrlimit(key)
try:
    smaller = (min(saved[0], 32), saved[1])
    print(r.prlimit(0, key, list(smaller)) == saved, r.getrlimit(key) == smaller)
    print(r.setrlimit(key, saved), r.getrlimit(key) == saved)
    r.setrlimit(key, (3, saved[1]))
    try:
        fd = os.dup(1)
    except OSError as error:
        print(error.errno)
    else:
        os.close(fd)
        raise AssertionError('descriptor allocation exceeded the soft limit')
    print(r.prlimit(0, key, saved) == (3, saved[1]))
    fd = os.dup(1)
    os.close(fd)
    for limits in ([8, 5], [1], None, (1.5, 1), (1, 1 << 65)):
        try:
            r.setrlimit(key, limits)
        except (ValueError, OverflowError, TypeError) as error:
            print(type(error).__name__, str(error))
    print(r.getrlimit(key) == saved)
finally:
    r.setrlimit(key, saved)
