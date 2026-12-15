# Covers: stdlib._datetime stdlib._pydatetime stdlib._csv stdlib._struct
from _datetime import date
from _pydatetime import timedelta
from _csv import reader
from _struct import pack, unpack
from os import path
from urllib import parse

print(date(2024, 2, 29).isoformat(), timedelta(days=2, hours=3).total_seconds() == 183600)
for row in reader(['7,42', '3,19']):
    print(unpack('>HH', pack('>HH', int(row[0]), int(row[1]))))
print(parse.quote(path.join('a', 'b c')))
