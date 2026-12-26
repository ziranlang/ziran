from datetime import date, datetime, timedelta, timezone
import dateutil
from dateutil.utils import default_tzinfo, today, within_delta
from dateutil.relativedelta import relativedelta, MO, FR

print(dateutil.easter.easter(2023).isoformat(), dateutil.parser.isoparse('2008-08-08').year)
print(dateutil.relativedelta.MO.weekday, dateutil.tz.UTC.tzname(None))
print(dateutil.utils.today().hour, today(timezone.utc).isoformat()[10:])
a = datetime(2023, 2, 28, 12)
b = default_tzinfo(a, timezone.utc)
print(b.isoformat(), default_tzinfo(b, timezone(timedelta(hours=2))) is b)
print(within_delta(a, a + timedelta(seconds=5), timedelta(seconds=5)))
print(within_delta(a, a - timedelta(seconds=6), timedelta(seconds=5)))
d = relativedelta(weeks=-2, days=-1.5, hours=2.25, months=15)
r = d.normalized()
print(d.weeks, r.days, r.hours, r.minutes, r.years, r.months)
print((a + d).isoformat(), (a + r).isoformat())
print((date(2024, 3, 1) + relativedelta(weekday=MO(2))).isoformat())
print((date(2024, 3, 1) + relativedelta(weekday=FR(-2))).isoformat())
