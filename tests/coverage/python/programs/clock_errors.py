# Covers: stdlib.time stdlib._strptime
from time import strptime, gmtime
from _strptime import _strptime

for text, fmt in [('2023-02-29','%Y-%m-%d'), ('13','%m'), ('abc','%Y'), ('2025tail','%Y'), ('2024','%Q'), ('12','%'), ('24:00','%H:%M'), ('+04:20:90','%z')]:
    for parse in [strptime, _strptime]:
        try:
            print(parse(text, fmt))
        except ValueError as e:
            print(type(e).__name__, str(e))
for bad in [float('nan'),float('inf'),'0']:
    try:
        gmtime(bad)
    except (ValueError, OverflowError, TypeError) as error:
        print(type(error).__name__, str(error))
