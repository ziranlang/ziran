# Covers: stdlib.imaplib
import imaplib as imap
from imaplib import ParseFlags, Int2AP, Internaldate2tuple, Time2Internaldate
from datetime import datetime, timedelta, timezone
import calendar
import time

for value in (0, 1, 15, 16, -31, 255, -4096, 3.9, 2**84 + 15):
    print(value, Int2AP(value))
for reply in (b'* 2 FETCH (FLAGS (\\Seen \\Answered $custom))', b'FLAGS ()', b'flags (x)',
              b'FLAGS (a) FLAGS (b  c\td)', b'FLAGS (\\Deleted', b'FLAGS (a\xff)'):
    print(ParseFlags(reply))
for reply in (b'1 (INTERNALDATE "29-Feb-2024 23:50:41 -0330")',
              b'INTERNALDATE " 1-Jan-2000 02:01:00 +0530"', b'no date',
              b'INTERNALDATE "1-Jan-2000 02:01:00 +0000"', b'INTERNALDATE "25-Xxx-2001 00:00:00 +0000"'):
    try:
        result = Internaldate2tuple(reply)
        if result is None:
            print(result)
        else:
            print(calendar.timegm(result) - result.tm_gmtoff)
    except KeyError as error:
        print(type(error).__name__, str(error))
for zone in (timezone.utc, timezone(timedelta(hours=5, minutes=45)), timezone(-timedelta(hours=4))):
    instant = datetime(2000, 2, 29, 8, 9, 1, tzinfo=zone)
    print(Time2Internaldate(instant))
for value in ('"preserve this"', 'no quotes', None, datetime(2001, 2, 3)):
    try:
        print(Time2Internaldate(value))
    except ValueError as error:
        print(str(error))
for stamp in (0, 946684800, 1700000000.75):
    encoded = Time2Internaldate(stamp)
    print(encoded == Time2Internaldate(time.localtime(stamp)), encoded == Time2Internaldate(tuple(time.localtime(stamp))))
    local = Internaldate2tuple(b'INTERNALDATE ' + encoded.encode())
    print(calendar.timegm(local) - local.tm_gmtoff)
