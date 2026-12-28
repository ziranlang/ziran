# Covers: stdlib.resource
import os
import resource as r

print(r.getpagesize() == os.sysconf('SC_PAGESIZE'), r.RLIM_INFINITY, r.error is OSError)
print(r.struct_rusage(range(16)))
fields = ('ru_utime', 'ru_stime', 'ru_maxrss', 'ru_ixrss', 'ru_idrss', 'ru_isrss',
          'ru_minflt', 'ru_majflt', 'ru_nswap', 'ru_inblock', 'ru_oublock',
          'ru_msgsnd', 'ru_msgrcv', 'ru_nsignals', 'ru_nvcsw', 'ru_nivcsw')
for who in (r.RUSAGE_SELF, r.RUSAGE_CHILDREN, r.RUSAGE_THREAD):
    row = r.getrusage(who)
    print(type(row) is r.struct_rusage, isinstance(row, tuple), len(row), row.n_fields,
          tuple(getattr(row, key) for key in fields) == tuple(row),
          all(type(v) is float and v >= 0 for v in row[:2]),
          all(type(v) is int and v >= 0 for v in row[2:]), row.ru_maxrss > 0 if who == 0 else True)
for fn, arg in ((r.getrusage, 999), (r.getrlimit, -1), (r.getrlimit, 16),
                (r.getrlimit, 1 << 66), (r.getrlimit, 2.5), (r.struct_rusage, [1])):
    try:
        fn(arg)
    except (ValueError, OverflowError, TypeError) as error:
        print(type(error).__name__, str(error))
