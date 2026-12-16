# Covers: stdlib.time
from time import struct_time, strftime, asctime

for fields in [(2024, 2, 29, 12, 34, 56, 3, 60, -1), (1970, 1, 1, 0, 0, 0, 3, 1, 0, 'GMT', 0), (2025, 4, 2, 7, 0, 15, 2, 92, 0, 'TEST', -12600)]:
    t = struct_time(fields)
    print(isinstance(t, tuple), type(t).__name__, len(t), t[1:4], t[-1], t == fields[:9])
    print(t.tm_year, t.tm_mon, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec, t.tm_wday, t.tm_yday, t.tm_isdst)
    print(t.tm_zone, t.tm_gmtoff, t.n_fields, t.n_sequence_fields, t.n_unnamed_fields)
    print(asctime(t), strftime('%F %T %I:%M %p %a %Z %z %%', t))
for n in [0, 8, 12]:
    try:
        struct_time(range(n))
    except TypeError as error:
        print(str(error))
