# Covers: stdlib.datetime
# Reads: stdlib.datetime.date.day stdlib.datetime.date.month stdlib.datetime.date.year stdlib.datetime.datetime.day stdlib.datetime.datetime.fold stdlib.datetime.datetime.hour stdlib.datetime.datetime.microsecond stdlib.datetime.datetime.minute stdlib.datetime.datetime.month stdlib.datetime.datetime.second stdlib.datetime.datetime.tzinfo stdlib.datetime.datetime.year stdlib.datetime.time.fold stdlib.datetime.time.hour stdlib.datetime.time.microsecond stdlib.datetime.time.minute stdlib.datetime.time.second stdlib.datetime.time.tzinfo stdlib.datetime.timedelta.days stdlib.datetime.timedelta.microseconds stdlib.datetime.timedelta.seconds
from datetime import date, datetime, time, timedelta, timezone

for stamp in (date(2024, 2, 29), datetime(2023, 4, 30, 6, 15)):
    print(stamp.year, stamp.month, stamp.day)
for stamp in (time(23, 45, 21, 2001), datetime(2023, 11, 5, 1, 30, 8, 3000, tzinfo=timezone.utc, fold=1)):
    print(stamp.hour, stamp.minute, stamp.second, stamp.microsecond, stamp.fold, stamp.tzinfo)
for delta in (timedelta(weeks=3, hours=25), timedelta(microseconds=-55)):
    print(delta.days, delta.seconds, delta.microseconds)
