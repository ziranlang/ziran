# Covers: stdlib.datetime.tzinfo
# Calls: stdlib.datetime.tzinfo.dst stdlib.datetime.tzinfo.fromutc stdlib.datetime.tzinfo.tzname stdlib.datetime.tzinfo.utcoffset
import datetime as dt

zone = dt.tzinfo()
for call in (lambda: zone.utcoffset(None), lambda: zone.dst(None), lambda: zone.tzname(None),
             lambda: zone.fromutc(None), lambda: zone.fromutc(dt.datetime(2023, 1, 2)),
             lambda: zone.fromutc(dt.datetime(2023, 1, 2, tzinfo=zone))):
    try:
        print(call())
    except (TypeError, ValueError, NotImplementedError) as error:
        print(type(error).__name__, str(error))
for zone in (dt.tzinfo(), dt.timezone.utc):
    for args in ((), (None,), (dt.date(2023, 1, 2),), (dt.datetime(2023, 1, 2),), (1, 2)):
        try:
            print(zone.fromutc(*args))
        except (TypeError, ValueError) as error:
            print(type(error).__name__, str(error))
    try:
        zone.fromutc(dt=None)
    except TypeError as error:
        print(str(error))
