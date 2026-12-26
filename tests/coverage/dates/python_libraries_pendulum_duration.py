import pendulum as p

for cls in [p.Duration, p.Interval]:
    print(cls.min.days, cls.max.days, cls.max.seconds, cls.resolution.microseconds)


def describe(d):
    print(d.years, d.months, d.weeks, d.days, d.remaining_days, d.hours, d.minutes,
          d.seconds, d.remaining_seconds, d.microseconds, d.invert)
    print(d.in_weeks(), d.in_days(), d.in_hours(), d.in_minutes(), d.in_seconds())
    print(int(d.total_weeks() * 100), int(d.total_days() * 100), int(d.total_hours() * 100),
          int(d.total_minutes() * 100), int(d.total_seconds() * 100))
    td = d.as_timedelta()
    print(td.days, td.seconds, td.microseconds, d.in_words(), d.in_words('fr', ', '))


describe(p.Duration(9, 3, 120, 5, 6, 7, 2, 1, 3))
describe(p.duration(days=-8, hours=-3, seconds=-17, microseconds=-500000))
print(p.duration().in_words(), p.duration(milliseconds=250).in_words())
a = p.datetime(2020, 2, 29, 19, 31, 55, 900000)
b = p.datetime(2022, 5, 10, 16, 10, 6, 100000)
for span in [p.Interval(a, b), p.interval(b, a), b.diff(a)]:
    describe(span)
    print(span.start.year, span.end.year, span.in_years(), span.in_months(), span.as_duration().in_words())
    print(span.start.diff_for_humans(span.end), p.format_diff(span), p.format_diff(span, absolute=True))
x = p.date(2024, 1, 31)
y = p.date(2024, 4, 30)
print(x.diff(y).in_words(), y.diff(x, False).in_months(), y.diff_for_humans(x))
for item in p.interval(x, y).range('months'):
    print(item.isoformat())
for item in p.interval(y, x).range('weeks', 5):
    print(item.isoformat())
t = p.time(8, 0, 2, 123456)
u = p.time(10, 59, 59)
print(t.diff(u).in_words(), u.diff(t, abs=False).in_seconds(), u.diff(t).invert)
print(t.diff_for_humans(u), u.diff_for_humans(t, locale='es'), t.diff_for_humans(t))
print(p.format_diff(p.duration(days=11)), p.format_diff(p.duration(months=11, days=16)))
