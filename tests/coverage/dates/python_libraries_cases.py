import pendulum as p
from datetime import date, datetime
from dateutil.relativedelta import relativedelta, MO
from dateutil import parser
import dateutil.easter
from dateutil.tz import tzutc, tzoffset

for y, m, d in [(1900, 2, 28), (2000, 2, 29), (2023, 12, 31), (2024, 1, 31), (2024, 3, 31)]:
    a = date(y, m, d)
    b = p.date(y, m, d)
    print((a + relativedelta(months=1)).isoformat(), (a - relativedelta(years=1, weeks=2, days=1)).isoformat())
    print((a + relativedelta(day=31)).isoformat(), (a + relativedelta(day=1, weekday=MO)).isoformat())
    print(b.add(months=1).format('YYYYMMDD'), b.subtract(years=1, weeks=2, days=1).to_date_string())
    print(b.days_in_month, b.day_of_year, b.quarter)
    for unit in ['day', 'week', 'month', 'year', 'decade', 'century']:
        print(b.start_of(unit).isoformat(), b.end_of(unit).isoformat())
    for method in [1, 2, 3]:
        print(dateutil.easter.easter(y, method).isoformat())
print((datetime(2024, 2, 29, 23, 59) + relativedelta(minutes=1, microseconds=42)).isoformat())
print(parser.isoparse('2024-03-01T01:02:03.123456+05:30').isoformat())
print(parser.parse('2000-02-29').isoformat())
print(datetime(2020, 1, 1, tzinfo=tzutc()).isoformat(), datetime(2020, 1, 1, tzinfo=tzoffset('X', -12600)).isoformat())
print(p.datetime(2024, 1, 31, 23, 45).add(months=1, minutes=30).isoformat())
print(p.naive(2024, 2, 1).end_of('month').isoformat())
print(p.parse('2024-03-01T01:02:03Z').start_of('day').isoformat())
print(p.from_timestamp(-1).isoformat())
try:
    p.date(2024, 3, 1).start_of('quarter')
except ValueError:
    print('invalid unit')
