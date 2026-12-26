from datetime import date, datetime
from dateutil import tz
from dateutil.easter import EASTER_JULIAN, EASTER_ORTHODOX, EASTER_WESTERN, easter
from dateutil.relativedelta import MO, TU, WE, TH, FR, SA, SU, relativedelta
from pendulum import Date, UTC, datetime as instant

for method in (EASTER_JULIAN, EASTER_ORTHODOX, EASTER_WESTERN):
    print(easter(2100, method).isoformat())
for weekday in (MO, TU, WE, TH, FR, SA, SU):
    print((date(2024, 3, 31) + relativedelta(weekday=weekday)).isoformat())
print(datetime(2024, 2, 29, tzinfo=tz.UTC).isoformat())
for y, m, d in [(1969, 12, 31), (2000, 2, 29), (2021, 1, 1), (2100, 3, 1)]:
    a = Date(y, m, d)
    print(a.year, a.month, a.day, a.weekday(), a.isoweekday(), a.toordinal())
    print(a.strftime('%Y-%m-%d'), a.replace(day=1).isoformat())
    b = instant(y, m, d, 23, 59, 58, 123456, tz=UTC)
    print(b.year, b.month, b.day, b.hour, b.minute, b.second, b.microsecond)
    print(b.weekday(), b.isoweekday(), b.toordinal(), b.days_in_month, b.day_of_year, b.quarter)
    print(b.to_date_string(), b.format('YYYY-MM-DD HH:mm:ss'), b.strftime('%Y-%m-%d'))
    print(b.subtract(days=1).isoformat(), b.replace(hour=0).isoformat())
    print(b.date().isoformat(), b.time().isoformat(), b.tzname(), int(b.timestamp()))
    for unit in ('hour', 'minute', 'second'):
        print(b.start_of(unit).isoformat(), b.end_of(unit).isoformat())
