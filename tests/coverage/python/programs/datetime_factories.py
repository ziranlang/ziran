# Covers: stdlib.datetime.MAXYEAR stdlib.datetime.MINYEAR stdlib.datetime.UTC stdlib.datetime.date.fromisocalendar stdlib.datetime.date.fromisoformat stdlib.datetime.date.fromordinal stdlib.datetime.date.fromtimestamp stdlib.datetime.date.max stdlib.datetime.date.min stdlib.datetime.date.resolution stdlib.datetime.date.today stdlib.datetime.datetime.combine stdlib.datetime.datetime.fromisocalendar stdlib.datetime.datetime.fromisoformat stdlib.datetime.datetime.fromordinal stdlib.datetime.datetime.fromtimestamp stdlib.datetime.datetime.max stdlib.datetime.datetime.min stdlib.datetime.datetime.now stdlib.datetime.datetime.resolution stdlib.datetime.datetime.strptime stdlib.datetime.datetime.today stdlib.datetime.datetime.utcfromtimestamp stdlib.datetime.datetime.utcnow stdlib.datetime.time.fromisoformat stdlib.datetime.time.max stdlib.datetime.time.min stdlib.datetime.time.resolution stdlib.datetime.timedelta.max stdlib.datetime.timedelta.min stdlib.datetime.timedelta.resolution stdlib.datetime.timezone.max stdlib.datetime.timezone.min
import datetime as dt

print(dt.MINYEAR, dt.MAXYEAR)
print(dt.date.min, dt.date.max, dt.date.resolution.days)
print(dt.datetime.min.isoformat(), dt.datetime.max.isoformat(), dt.datetime.resolution.microseconds)
print(dt.time.min.isoformat(), dt.time.max.isoformat(), dt.time.resolution.microseconds)
print(dt.timedelta.min.days, dt.timedelta.max.days, dt.timedelta.resolution.microseconds)
print(dt.timezone.min.tzname(None), dt.timezone.max.tzname(None))
print(dt.date.fromisocalendar(2020, 53, 7), dt.datetime.fromisocalendar(2020, 53, 7).isoformat())
print(dt.date.fromordinal(730179), dt.datetime.fromordinal(730179).isoformat())
print(dt.date.fromisoformat('2024-02-29'), dt.datetime.fromisoformat('2024-02-29T05:03:02').isoformat())
clock = dt.time.fromisoformat('07:15:32.123456')
print(clock.isoformat(), dt.datetime.combine(dt.date(2024, 2, 29), clock).isoformat())
print(dt.datetime.strptime('2024-02-29 01:02:03', '%Y-%m-%d %H:%M:%S').isoformat())
print(dt.datetime.fromtimestamp(951827696, dt.UTC).isoformat())
print(dt.date.fromtimestamp(951827696), dt.datetime.utcfromtimestamp(951827696).isoformat())
print(1 <= dt.date.today().month <= 12, 1 <= dt.datetime.today().month <= 12)
print(0 <= dt.datetime.now().hour <= 23, 0 <= dt.datetime.utcnow().hour <= 23)
