from io import BytesIO
from datetime import datetime, timezone

import pendulum as p

paris = p.Timezone('Europe/Paris')
fixed = p.FixedTimezone(-12600)
print(paris.name, paris.key)
print(fixed.name, fixed.offset)

for zone in [paris, fixed]:
    for month in [1, 7]:
        local = zone.datetime(2024, month, 1, 1, 15, 30, 123456)
        print(local.isoformat(), zone.tzname(local))
        print(int(zone.dst(local).total_seconds()), int(zone.utcoffset(local).total_seconds()))
        wall = datetime(2024, month, 1, 1, 15)
        print(zone.convert(wall).isoformat())
        print(zone.convert(wall.replace(tzinfo=timezone.utc)).isoformat())
        print(zone.fromutc(wall.replace(tzinfo=zone)).isoformat())


print(paris is p.Timezone(paris.key), paris is p.Timezone.no_cache(paris.key))
p.Timezone.clear_cache(only_keys=[paris.key])
print(paris is p.Timezone(paris.key))
stream = b'TZif' + bytes(35) + b'\x01\x00\x00\x00\x04' + bytes(6) + b'UTC\x00'
custom = p.Timezone.from_file(BytesIO(stream), key='Test/Fixed')
print(custom.key, custom.tzname(None), custom.utcoffset(None), custom.dst(None))
print(paris == p.Timezone.no_cache('Europe/Paris'), repr(paris), str(fixed))
