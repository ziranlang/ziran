# Covers: stdlib.time
# Calls: stdlib.time.struct_time
import time

x = time.struct_time((2001, 9, 9, 1, 46, 40, 6, 252, 0), {'tm_gmtoff': 3600, 'tm_zone': 'CET'})
print(x, x.tm_gmtoff, x.tm_zone, time.strftime('%z/%Z', x))
try:
    x.tm_year = 2004
except AttributeError as e:
    print(type(e).__name__, str(e))
try:
    del x.tm_sec
except AttributeError as e:
    print(type(e).__name__, str(e))
print(time.ctime(0), time.ctime(1000000000), len(time.asctime()))
