from datetime import datetime
from dateutil.parser import parser, parserinfo, parse, ParserError, UnknownTimezoneWarning

info = parserinfo(dayfirst=True)
print(info.AMPM[1], info.HMS[0], info.MONTHS[8], info.WEEKDAYS[5])
print(info.JUMP, info.PERTAIN, info.UTCZONE, len(info.TZOFFSET))
print(info.month('sePT'), info.weekday('Sunday'), info.hms('Minutes'), info.ampm('p'))
print(info.jump('AT'), info.pertain('Of'), info.utczone('GMT'), info.tzoffset('utc'), info.tzoffset('PST'))
print(info.convertyear(99), info.convertyear(14), info.convertyear(8, True))

class Result:
    def __init__(self):
        self.year = 5
        self.century_specified = False
        self.tzname = 'z'
        self.tzoffset = None

r = Result()
print(info.validate(r), r.year, r.tzname, r.tzoffset)
p = parser(info)
for text in ('02/03/2024', 'Thu, 29 Feb 2024 18:20:32 +0530', 'July 5th, 1999 3:12 PM', '2024-02-29T23:59:01.0123Z'):
    print(p.parse(text).isoformat())
print(parse('04/05/06', yearfirst=True).isoformat())
print(parse('February 2024', default=datetime(2023, 1, 31, 10)).isoformat())
print(parse('Monday', default=datetime(2024, 1, 31)).isoformat())
print(parse('2020-03-07 15:00 CST', tzinfos={'CST': -21600}).isoformat())
print(parse('2020-03-07 15:00 +0400', ignoretz=True).isoformat())
print(parse('created on May 8, 2017', fuzzy=True).isoformat())
try:
    parse('not a date')
except ParserError as exc:
    print(exc.args)
for err in (ParserError('bad date'), UnknownTimezoneWarning('bad zone')):
    err.add_note('details')
    print(err.args, err.__notes__, err.with_traceback(None) is err)
