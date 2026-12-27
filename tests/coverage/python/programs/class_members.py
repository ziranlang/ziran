# Covers: stdlib.datetime.datetime.isoformat stdlib.datetime.datetime.day stdlib.io.BytesIO.read stdlib.io.BytesIO.closed
import datetime as dt
import io

stamp = dt.datetime(2024, 2, 29, 3, 4, 5)
iso = dt.datetime.isoformat
print(type(stamp) is dt.datetime, isinstance(stamp, dt.datetime), iso(stamp, sep=' '))
print(dt.datetime.day.__get__(stamp, dt.datetime), dt.datetime.day.__get__(None, dt.datetime) is dt.datetime.day)
f = io.BytesIO(b'abc')
read = io.BytesIO.read
print(read(f, 2), io.BytesIO.closed.__get__(f))
f.close()
print(io.BytesIO.closed.__get__(f))
for method in (iso, read):
    for args in ((), (42,), (None,)):
        try:
            method(*args)
        except TypeError as exc:
            print(str(exc))
print(dt.datetime.day is dt.date.day, dt.datetime.day.__get__(stamp.date()))
for field in (dt.datetime.day, io.BytesIO.closed):
    for args in ((), (None,), (1,), (None, None), (1, 2, 3)):
        try:
            field.__get__(*args)
        except TypeError as exc:
            print(str(exc))
