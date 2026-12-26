from datetime import datetime, timedelta
from dateutil.tz import tzoffset, tzutc
import pendulum as p

for zone in [tzutc(), tzoffset('West', -12600), tzoffset('East', 20700), tzoffset(None, 3600)]:
    stamp = datetime(2024, 3, 1, 0, 15, tzinfo=zone)
    print(zone.tzname(stamp), int(zone.utcoffset(stamp).total_seconds()), zone.dst(stamp).days)
    print(zone.fromutc(stamp).isoformat(), zone.is_ambiguous(stamp))
print(p.DateTime(2024, 2, 29).for_json(), p.date(2024, 2, 29).for_json())
print(p.Time.min.isoformat(), p.Time.max.isoformat(), p.Time.resolution.microseconds)
for clock in [p.time(0), p.Time(23, 59, 59, 999999), p.Time.fromisoformat('12:30:19.123456')]:
    print(clock.hour, clock.minute, clock.second, clock.microsecond, clock.fold)
    print(clock.tzinfo, clock.tzname(), clock.utcoffset(), clock.dst())
    print(clock.isoformat(), clock.for_json(), clock.strftime('%H:%M:%S'), clock.format('HH:mm:ss'))
    print(clock.add(microseconds=1).isoformat(), clock.subtract(minutes=45).isoformat())
    print(clock.add_timedelta(timedelta(seconds=2)).isoformat(), clock.subtract_timedelta(timedelta(hours=1)).isoformat())
    print(clock.replace(minute=37).add(hours=24).isoformat())

for cls in [p.Date, p.DateTime]:
    print(cls.fromordinal(719163).isoformat(), cls.fromisocalendar(2020, 53, 7).isoformat())
    print(cls.fromisoformat('2000-02-29').isoformat())
