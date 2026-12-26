import dateutil.rrule
from datetime import datetime
from dateutil.rrule import (YEARLY, MONTHLY, WEEKLY, DAILY, HOURLY, MINUTELY,
                            SECONDLY, MO, TU, WE, TH, FR, SA, SU, rrule,
                            rruleset, rrulestr)


def show(items):
    print([item.isoformat() for item in items])


start = datetime(2024, 1, 31, 9, 15, 27)
for freq in (YEARLY, MONTHLY, WEEKLY, DAILY, HOURLY, MINUTELY, SECONDLY):
    print(freq, dateutil.rrule.YEARLY)
    show(list(rrule(freq, start, interval=2, count=3)))
for day in (MO, TU, WE, TH, FR, SA, SU):
    print(day.weekday)
    show(list(rrule(MONTHLY, start, byweekday=day(-1), count=2)))
show(list(rrule(MONTHLY, start, byweekday=(MO, TU, WE, TH, FR),
                bysetpos=-1, count=4)))
rule = rrule(DAILY, start, count=12, cache=True)
end = datetime(2024, 2, 4, 9, 15, 27)
print(rule.count(), rule.before(start), rule.after(end).isoformat())
print(rule.before(end, inc=True).isoformat())
show(rule.between(start, end))
show(list(rule.xafter(end, count=3, inc=True)))
show(list(rule.replace(count=4, freq=WEEKLY, wkst=SU, byweekday=(MO, FR))))
series = rruleset(cache=True)
series.rrule(rule)
series.rdate(start)
series.rdate(datetime(2024, 2, 14))
series.exrule(rrule(WEEKLY, start, byweekday=(SA, SU), count=4))
series.exdate(datetime(2024, 2, 1, 9, 15, 27))
print(series.count(), series.before(end).isoformat(), series.after(end).isoformat())
show(series.between(start, end, inc=True))
show(list(series.xafter(end, count=4)))
show(list(series))
show(list(rrulestr('FREQ=MONTHLY;BYDAY=-1TU;COUNT=3', dtstart=start)))
show(list(rrulestr('DTSTART:20240228T120000Z\nRRULE:FREQ=DAILY;COUNT=4\n'
                   'EXDATE:20240229T120000Z\nRDATE:20240304T120000Z')))
show(list(rrulestr('FREQ=DAILY;UNTIL=20240202T091527', dtstart=start)))
show(list(rrule(DAILY, start).xafter(end, count=3)))
