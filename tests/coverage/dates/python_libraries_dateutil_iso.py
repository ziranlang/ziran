from dateutil.parser import isoparser, isoparse
from dateutil.tz import UTC

p = isoparser(sep='T')
for text in ('2024', '2024-02', '2024060', '2020-W53-7', '2024W011'):
    print(p.parse_isodate(text).isoformat())
for text in ('2024-02-29T24:00Z', '2024060T084501,1234567-0330', '2001-W01-1T09+02'):
    print(p.isoparse(text).isoformat())
print(isoparse(b'19991231T235959Z').isoformat())
print(p.parse_isotime('11:30:04.05+05:45').isoformat())
print(p.parse_tzstr('-00:00') is UTC, p.parse_tzstr('+00', False) is UTC)
print(p.parse_tzstr('-04:30').utcoffset(None).total_seconds() == -16200)
for text in ('2023-366', '2024-02-29 09:00', '2024-01-01T24:01', '2023-01-01T00:00+25'):
    try:
        p.isoparse(text)
    except ValueError:
        print('invalid', text)
