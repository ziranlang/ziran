# Covers: stdlib.time stdlib._strptime
import time, _strptime

for value, fmt in [('2024-02-29 23:59:58', '%Y-%m-%d %H:%M:%S'), ('Sun Jan  1 00:00:00 2023', '%a %b %d %H:%M:%S %Y'), ('1900 060', '%Y %j'), ('69/3/1 1:01 PM', '%y/%m/%d %I:%M %p'), ('12:04:07.24+03:30', '%H:%M:%S.%f%z'), ('2020-06-01 -021530.75', '%Y-%m-%d %z'), ('2026-11-15 UTC', '%Y-%m-%d %Z')]:
    t = time.strptime(value, fmt)
    print(t, t.tm_zone, t.tm_gmtoff, t == _strptime._strptime_time(value, fmt))
    print(_strptime._strptime(value, fmt))
print(time.strptime('Sun Nov  6 08:49:37 1994'))
