# Covers: stdlib._sre
import _sre


class Number:
    def __index__(self):
        return 71


print(_sre.getcodesize(), _sre.CODESIZE, _sre.MAXREPEAT, _sre.MAXGROUPS, _sre.MAGIC)
points = [ord(ch) for ch in '0aZßİΣſKﬀᾀЖ𐐀🙂']
points.extend([Number(), -1, 0x110000, 2**31, -2**31-1, 3.5])
for func in (_sre.ascii_iscased, _sre.ascii_tolower, _sre.unicode_iscased, _sre.unicode_tolower):
    for point in points:
        try:
            print(func(point))
        except (TypeError, OverflowError) as error:
            print(type(error).__name__, str(error))
