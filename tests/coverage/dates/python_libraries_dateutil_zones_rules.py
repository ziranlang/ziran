from datetime import datetime, timedelta
from dateutil import tz
from dateutil.relativedelta import SU, relativedelta


def show(zone, dt):
    print(dt.isoformat(), dt.fold, zone.tzname(dt), zone.utcoffset(dt),
          zone.dst(dt), zone.is_ambiguous(dt))


# tzrange expresses both transitions in standard time. POSIX uses local time.
eastern = tz.tzrange('EST', timedelta(hours=-5), 'EDT', timedelta(hours=-4),
                     start=relativedelta(month=3, day=1, weekday=SU(2), hours=2),
                     end=relativedelta(month=11, day=1, weekday=SU(1), hours=1))
parsed = tz.tzstr('EST5EDT,M3.2.0/2,M11.1.0/2')
print(eastern == parsed, eastern == tz.tzrange('EST', -18000, 'EDT'))
for zone in (eastern, parsed):
    for year in (2024, 2025):
        start, end = zone.transitions(year)
        print(start.isoformat(), end.isoformat())
    gap = datetime(2024, 3, 10, 2, 30, tzinfo=zone)
    print(tz.datetime_exists(gap), tz.resolve_imaginary(gap).isoformat())
    for hour, minute in ((6, 59), (7, 0)):
        show(zone, zone.fromutc(datetime(2024, 3, 10, hour, minute, tzinfo=zone)))
    for hour in (5, 6, 7):
        show(zone, zone.fromutc(datetime(2024, 11, 3, hour, 30, tzinfo=zone)))
    repeated = datetime(2024, 11, 3, 1, 30, tzinfo=zone)
    show(zone, repeated)
    show(zone, tz.enfold(repeated))

for zone in (tz.tzrange('EST', -18000, 'EDT'), tz.tzstr('EST5EDT')):
    start, end = zone.transitions(2024)
    print(start.isoformat(), end.isoformat())

for zone in (tz.tzrange('NPT', 20700), tz.tzstr('GMT+3'),
             tz.tzstr('GMT+3', posix_offset=True), tz.tzstr('IST-5:30')):
    print(zone.transitions(2024), zone.tzname(None), zone.utcoffset(None), zone.dst(None))
    show(zone, zone.fromutc(datetime(2024, 1, 1, tzinfo=zone)))

for spec in ('AEST-10AEDT,M10.1.0,M4.1.0/3', 'X0Y-0030,J60/1:15,J300/2',
             'X0Y,59,299', 'EST5EDT,M3.2.0/0200,M11.1.0/0200'):
    zone = tz.tzstr(spec)
    start, end = zone.transitions(2024)
    print(repr(zone), start.isoformat(), end.isoformat(), zone.hasdst)
    print(zone.tzname(None), zone.utcoffset(None), zone.dst(None))
    for month in (1, 7):
        show(zone, datetime(2024, month, 1, tzinfo=zone))

try:
    tz.tzstr('EST5EDT,M3.2.0')
except ValueError:
    print('invalid rule')
try:
    eastern.fromutc(datetime(2024, 1, 1))
except ValueError:
    print('wrong zone')
try:
    parsed.fromutc(None)
except TypeError:
    print('invalid datetime')
