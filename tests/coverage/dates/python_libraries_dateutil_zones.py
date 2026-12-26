from datetime import datetime, timezone
from io import BytesIO
import dateutil
from dateutil import tz, zoneinfo
from dateutil.tz import DeprecatedTzFormatWarning
from dateutil.zoneinfo import get_zonefile_instance

print(tz.tzwin is None, tz.tzwinlocal is None)
ny = tz.gettz('America/New_York')
print(ny is tz.gettz('America/New_York'), tz.gettz('Missing/Zone') is None)
fall = datetime(2024, 11, 3, 1, 30, tzinfo=ny)
for dt in (fall, tz.enfold(fall), tz.enfold(fall, fold=0)):
    print(dt.isoformat(), dt.fold, dt.tzname(), tz.datetime_ambiguous(dt), tz.datetime_exists(dt))
print(tz.resolve_imaginary(fall) is fall)
for key, dt in [('America/New_York', datetime(2024, 3, 10, 2, 15)),
                ('Australia/Lord_Howe', datetime(2024, 10, 6, 2, 10)),
                ('Pacific/Kiritimati', datetime(1994, 12, 31, 12))]:
    zone = tz.gettz(key)
    aware = dt.replace(tzinfo=zone)
    print(tz.datetime_exists(dt, tz=zone), tz.datetime_ambiguous(aware),
          aware.isoformat(), tz.resolve_imaginary(aware).isoformat())
for zone in (tz.tzfile('/usr/share/zoneinfo/America/New_York'), tz.tzlocal()):
    dt = datetime(2026, 11, 1, 1, 30, tzinfo=zone)
    print(zone.tzname(dt), int(zone.utcoffset(dt).total_seconds()),
          int(zone.dst(dt).total_seconds()), zone.is_ambiguous(dt))
    local = zone.fromutc(datetime(2026, 11, 1, 6, 30, tzinfo=zone))
    print(local.isoformat(), local.fold)
print(tz.gettz('UTC').utcoffset(None), tz.gettz().tzname(datetime(2026, 7, 1)))
warning = DeprecatedTzFormatWarning('legacy')
print(warning.args, warning.add_note('use POSIX'), warning.__notes__)
print(warning.with_traceback(None) is warning)
db = get_zonefile_instance()
print(db is dateutil.zoneinfo.get_zonefile_instance(), db.metadata, len(db.zones))
print(db.get('UTC'), db.get('missing', 42), zoneinfo.gettz('UTC'), zoneinfo.gettz_db_metadata())
other = get_zonefile_instance(new_instance=True)
print(db is other, other is get_zonefile_instance())
# TZif v1, one standard type, no transitions, UTC+05:45.
stream = BytesIO(b'TZif' + b'\0' * 35 + b'\1\0\0\0\4\0\0\x50\xdc\0\0NPT\0')
kathmandu = tz.tzfile(stream, filename='Kathmandu')
print(stream.closed, datetime(2024, 1, 1, tzinfo=kathmandu).isoformat())
print(tz.datetime_ambiguous(fall, timezone.utc), tz.datetime_exists(fall, timezone.utc))
print(tz.tzlocal().utcoffset(datetime(2020, 7, 1)))
