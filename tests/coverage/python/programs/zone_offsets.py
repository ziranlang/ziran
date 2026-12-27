# Covers: stdlib.zoneinfo stdlib._zoneinfo
from datetime import datetime, timedelta
from io import BytesIO
from struct import pack
import _zoneinfo
from _zoneinfo import ZoneInfo as NativeZone
import zoneinfo
from zoneinfo import ZoneInfo, ZoneInfoNotFoundError

print(_zoneinfo.__name__, NativeZone is ZoneInfo, _zoneinfo.ZoneInfo is ZoneInfo)
print(ZoneInfo is zoneinfo.ZoneInfo, ZoneInfoNotFoundError is zoneinfo.ZoneInfoNotFoundError)
for seconds, name in ((-12600, b'NST'), (0, b'UTC'), (20700, b'NPT')):
    # One TZif v1 local-time record with a signed offset and no transitions.
    data = b'TZif' + bytes(16) + pack('>6I', 0, 0, 0, 0, 1, len(name) + 1)
    data += pack('>iBB', seconds, 0, 0) + name + b'\0'
    zone = NativeZone.from_file(BytesIO(data), key='Test/' + name.decode('ascii'))
    print(zone.key, zone.tzname(None), zone.utcoffset(None), zone.dst(None))
    instant = datetime(2024, 2, 29, 5, 0, tzinfo=zone)
    print(zone.fromutc(instant).isoformat(), instant.tzname())
    for offset in (zone.utcoffset(instant), zone.dst(instant), instant.utcoffset(), instant.dst()):
        value = offset.total_seconds()
        print(value, type(value) is float, (offset + timedelta(seconds=1)).total_seconds())
for bad in (b'', b'invalid'):
    try:
        ZoneInfo.from_file(BytesIO(bad))
    except ValueError as error:
        print(type(error).__name__)
