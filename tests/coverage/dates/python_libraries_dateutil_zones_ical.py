from datetime import datetime
import io
from dateutil.tz import tzical


zones = tzical(io.StringIO("""BEGIN:VTIMEZONE
TZID:America/New_York
BEGIN:DAYLIGHT
DTSTART:20070311T020000
RRULE:FREQ=YEARLY;BYMONTH=3;BYDAY=2SU
TZOFFSETFROM:-0500
TZOFFSETTO:-0400
TZNAME:EDT
END:DAYLIGHT
BEGIN:STANDARD
DTSTART:20071104T020000
RRULE:FREQ=YEARLY;BYMONTH=11;BYDAY=1SU
TZOFFSETFROM:-0400
TZOFFSETTO:-0500
TZNAME:EST
END:STANDARD
END:VTIMEZONE
"""))
zone = zones.get('America/New_York')
print(zones.keys(), zones.get() is zone, zones.get('Missing'))


def show(local):
    print(local.isoformat(), local.fold, local.tzname(), local.utcoffset(), local.dst())


show(datetime(2024, 3, 10, 1, 59, tzinfo=zone))
show(datetime(2024, 3, 10, 3, 0, tzinfo=zone))
show(datetime(2024, 11, 3, 1, 30, tzinfo=zone, fold=0))
show(datetime(2024, 11, 3, 1, 30, tzinfo=zone, fold=1))
show(datetime(2024, 11, 3, 2, 0, tzinfo=zone))
show(zone.fromutc(datetime(2024, 11, 3, 6, 30, tzinfo=zone)))
show(datetime(1990, 6, 1, tzinfo=zone))

calendar = """BEGIN:VCALENDAR
BEGIN:VTIMEZONE
TZID:Half
 Hour
BEGIN:STANDARD
DTSTART;VALUE=DATE-TIME:20200101T000000
TZOFFSETFROM:+0600
TZOFFSETTO:+0530
TZNAME:Standard
END:STANDARD
BEGIN:DAYLIGHT
DTSTART:20200401T000000
RDATE:20210401T000000,20220401T000000,20230401T000000
EXRULE:FREQ=YEARLY;INTERVAL=3
EXDATE:20210401T000000
TZOFFSETFROM:+0530
TZOFFSETTO:+0600
TZNAME:Summer
END:DAYLIGHT
BEGIN:STANDARD
DTSTART:20201001T000000
RRULE:FREQ=YEARLY;COUNT=3
TZOFFSETFROM:+0600
TZOFFSETTO:+0530
TZNAME:Winter
END:STANDARD
END:VTIMEZONE
BEGIN:VTIMEZONE
TZID:Seconds
BEGIN:STANDARD
DTSTART:19000101T000000
TZOFFSETFROM:-003015
TZOFFSETTO:-003015
END:STANDARD
END:VTIMEZONE
END:VCALENDAR
"""
stream = io.StringIO(calendar)
multiple = tzical(fileobj=stream)
print(multiple.keys(), stream.closed)
half = multiple.get(tzid='HalfHour')
show(datetime(2021, 5, 1, tzinfo=half))
show(datetime(2022, 5, 1, tzinfo=half))
show(datetime(2023, 5, 1, tzinfo=half))
print(multiple.get('Seconds').utcoffset(datetime(1901, 1, 1)))
try:
    multiple.get()
except ValueError as error:
    print(str(error))
for bad in ['', 'BEGIN:VCALENDAR', 'BEGIN:VTIMEZONE\nEND:VTIMEZONE']:
    try:
        tzical(io.StringIO(bad)).get()
    except ValueError as error:
        print(str(error))
