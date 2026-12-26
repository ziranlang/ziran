# Covers: stdlib.time stdlib._strptime
# Calls: stdlib.datetime.datetime.weekday stdlib.time.strptime
from time import strftime, strptime
from _strptime import _strptime_datetime
from datetime import datetime

for text, fmt in [('2020-W53-5', '%G-W%V-%u'), ('1970 00 4', '%Y %U %w'), ('2024 02 1', '%Y %W %w'), ('2000 060', '%Y %j'), ('2024 366', '%Y %j'), ('January 1, 2023', '%B %d, %Y'), ('1999%12%31', '%Y%%%m%%%d')]:
    t = strptime(text, fmt)
    print(t, strftime('%G-W%V-%u', t))
for s in ['2024-03-01 09:12:04.00091+0100', '2020-11-29 14:51:17.123456-03:30', '2026-05-02 00:00:00.0Z']:
    dt = _strptime_datetime(datetime, s, '%Y-%m-%d %H:%M:%S.%f%z')
    print(dt.isoformat(), dt.microsecond, dt.weekday())
