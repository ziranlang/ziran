from io import BytesIO
from datetime import datetime, timedelta, timezone, tzinfo
from zoneinfo import ZoneInfo, ZoneInfoNotFoundError

ny = ZoneInfo('America/New_York')
print(ny.key, str(ny), repr(ny), isinstance(ny, tzinfo))
print(ny is ZoneInfo(ny.key), ny is ZoneInfo.no_cache(ny.key))
for zone in (ny, ZoneInfo.no_cache('Asia/Kathmandu'), ZoneInfo('UTC')):
    for month in (1, 7):
        date = datetime(2024, month, 15)
        print(zone.tzname(date), zone.utcoffset(date).total_seconds(), zone.dst(date).total_seconds())
for month, day, hour in ((3, 10, 2), (11, 3, 1)):
    for fold in (0, 1):
        t = datetime(2024, month, day, hour, 30, tzinfo=ny, fold=fold)
        print(t.isoformat(), t.tzname(), t.utcoffset(), t.dst(), int(t.timestamp()))
        u = t.astimezone(timezone.utc)
        back = datetime.fromtimestamp(t.timestamp(), ny)
        print(u.isoformat(), back.isoformat(), back.fold, t == u, t - u)
        print(t.strftime('%z %Z'), t.timetuple()[8], t.utctimetuple()[3])

first = datetime(2024, 11, 3, 1, 30, tzinfo=ny)
second = first.replace(fold=1)
print(first == second, first - second, hash(first) == hash(second))
print((second + timedelta(hours=1)).isoformat(), second.timetz().isoformat())
for stamp in (1710053999, 1710054000, 1730613599, 1730613600, 1730617199, 1730617200):
    local = datetime.fromtimestamp(stamp, ny)
    print(local.isoformat(), local.fold, int(local.timestamp()))
for key, year, month, day, hour, minute in (
    ('Australia/Lord_Howe', 2024, 4, 7, 1, 45),
    ('Australia/Lord_Howe', 2050, 1, 1, 0, 0),
    ('Asia/Kathmandu', 1986, 1, 1, 0, 5),
    ('Pacific/Apia', 2011, 12, 30, 12, 0),
    ('Europe/Dublin', 2024, 1, 15, 12, 0),
    ('Europe/Paris', 1890, 1, 1, 12, 0),
    ('America/Asuncion', 2026, 7, 1, 12, 0),
    ('America/New_York', 2100, 7, 1, 12, 0),
):
    zone = ZoneInfo(key)
    for fold in (0, 1):
        t = datetime(year, month, day, hour, minute, tzinfo=zone, fold=fold)
        print(key, t.isoformat(), zone.tzname(t), zone.utcoffset(t), zone.dst(t))
        print(t.astimezone(timezone.utc).isoformat())

utc = ZoneInfo('UTC')
for zone in (ny, utc):
    print(zone.utcoffset(None), zone.dst(None), zone.tzname(None))
print(ny.fromutc(datetime(2024, 11, 3, 6, tzinfo=ny)).fold)
try:
    ny.fromutc(datetime(2024, 1, 1, tzinfo=utc))
except ValueError:
    print('wrong zone')
try:
    ZoneInfo('../UTC')
except ValueError:
    print('invalid key')
try:
    ZoneInfo('Nowhere/Missing')
except ZoneInfoNotFoundError as error:
    print(error.args[0])
ZoneInfo.clear_cache(only_keys=[ny.key])
print(ny is ZoneInfo(ny.key), utc is ZoneInfo('UTC'))
ZoneInfo.clear_cache()
print(utc is ZoneInfo('UTC'))

# A TZif v1 stream with a single fixed UTC type, independent of host paths.

stream = b'TZif' + bytes(35) + b'\x01\x00\x00\x00\x04' + bytes(6) + b'UTC\x00'
custom = ZoneInfo.from_file(BytesIO(stream), key='Test/Fixed')
print(custom.key, custom.tzname(None), custom.utcoffset(None), custom.dst(None))
try:
    ZoneInfo.from_file(BytesIO(b'bad'))
except ValueError:
    print('invalid TZif')
