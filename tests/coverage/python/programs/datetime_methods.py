# Covers: stdlib.datetime.UTC stdlib.datetime.timezone.utc
# Calls: stdlib.datetime.date.ctime stdlib.datetime.date.isocalendar stdlib.datetime.date.isoweekday stdlib.datetime.date.replace stdlib.datetime.date.strftime stdlib.datetime.date.timetuple stdlib.datetime.date.toordinal stdlib.datetime.date.weekday stdlib.datetime.datetime.astimezone stdlib.datetime.datetime.ctime stdlib.datetime.datetime.date stdlib.datetime.datetime.dst stdlib.datetime.datetime.isocalendar stdlib.datetime.datetime.isoweekday stdlib.datetime.datetime.replace stdlib.datetime.datetime.strftime stdlib.datetime.datetime.time stdlib.datetime.datetime.timestamp stdlib.datetime.datetime.timetuple stdlib.datetime.datetime.timetz stdlib.datetime.datetime.toordinal stdlib.datetime.datetime.tzname stdlib.datetime.datetime.utcoffset stdlib.datetime.datetime.utctimetuple stdlib.datetime.time stdlib.datetime.time.dst stdlib.datetime.time.replace stdlib.datetime.time.strftime stdlib.datetime.time.tzname stdlib.datetime.time.utcoffset stdlib.datetime.timezone.dst stdlib.datetime.timezone.fromutc stdlib.datetime.timezone.tzname stdlib.datetime.timezone.utcoffset stdlib.datetime.timedelta.total_seconds
import datetime as dt

zone = dt.timezone(dt.timedelta(hours=5, minutes=30), 'IST')
instant = dt.datetime(2024, 2, 29, 21, 10, 5, 123456, zone)
print(dt.UTC is dt.timezone.utc)
for day in (dt.date(2024, 2, 29), instant):
    print(day.ctime(), day.toordinal(), day.weekday(), day.isoweekday())
    print(list(day.isocalendar()), list(day.timetuple()))
    print(day.strftime('%Y %m %d %a %j %H:%M:%S'), day.replace(2020).isoformat())
for clock in (dt.time(21, 10, 5, 123456, zone), instant):
    print(clock.dst(), clock.tzname(), clock.utcoffset().total_seconds())
    print(clock.strftime('%H:%M:%S'), clock.replace(hour=4).isoformat())
print(instant.date().isoformat(), instant.time().isoformat(), instant.timetz().isoformat())
print(instant.astimezone(dt.UTC).isoformat(), instant.timestamp(), list(instant.utctimetuple()))
print(zone.dst(instant), zone.tzname(instant), zone.utcoffset(instant).total_seconds())
print(zone.fromutc(instant).isoformat())
delta = dt.timedelta(days=-1, seconds=3, microseconds=500000)
print(delta.total_seconds())
