# Covers: stdlib.datetime.timedelta
from datetime import timedelta

for value in (timedelta(), timedelta(seconds=7), timedelta(hours=-4),
              timedelta(seconds=-1, microseconds=1), timedelta.resolution,
              timedelta(days=4, microseconds=999999), timedelta.min, timedelta.max):
    for operation in (lambda x: +x, lambda x: -x, abs):
        try:
            result = operation(value)
            print(result.days, result.seconds, result.microseconds, result is value)
        except OverflowError as error:
            print(type(error).__name__, str(error))
