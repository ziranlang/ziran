# Covers: stdlib.calendar stdlib.time
import calendar
import time

for year in [1899, 1900, 1999, 2000, 2004, 2100, 2400]:
    print(calendar.isleap(year), calendar.leapdays(year, year + 4))
    first, length = calendar.monthrange(year, 2)
    print(calendar.weekday(year, 1, 1), first, length)
    print(calendar.monthcalendar(year, 2))
for stamp in [-1, 0, 951782400, 1609459200, 2147483647, 2147483648]:
    value = time.gmtime(stamp)
    print(value.tm_year, value.tm_mon, value.tm_mday, value.tm_wday, value.tm_yday)
    print(value.tm_hour, value.tm_min, value.tm_sec, value.tm_isdst)
    print(time.strftime('%G-W%V-%u %H:%M:%S', value))
