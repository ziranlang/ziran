"""Conversion protocols and result types, compared verbatim with CPython."""
import math


events = []


class Hooks:
    def __abs__(self):
        events.append('abs')
        return 'absolute'

    def __int__(self):
        events.append('int')
        return -11

    def __float__(self):
        events.append('float')
        return -3.25

    def __index__(self):
        events.append('index')
        return 2

    def __ceil__(self):
        events.append('ceil')
        return 'up'

    def __floor__(self):
        events.append('floor')
        return 'down'

    def __trunc__(self):
        events.append('trunc')
        return 'truncate'


class Index:
    def __index__(self):
        events.append('index')
        return 3


class Invalid:
    def __int__(self):
        events.append('bad-int')
        return 3.0

    def __float__(self):
        events.append('bad-float')
        return 3

    def __index__(self):
        events.append('bad-index')
        return 4.0


class InvalidIndex:
    def __index__(self):
        return '4'


class Raises:
    def __float__(self):
        events.append('raises')
        raise RuntimeError('conversion')

    def __index__(self):
        raise AssertionError('conversion retried')


def probe(label, function, value):
    try:
        result = function(value)
        print(label, type(result).__name__, repr(result))
    except (ValueError, TypeError, OverflowError, RuntimeError) as error:
        print(label, type(error).__name__)


for value in (False, True, 0, -3, 9007199254740993, -10**50, 0.0, -0.0,
              -0.25, 0.25, -3.5, 4.0, 1e30, float('nan'), float('inf'),
              float('-inf'), '2', None, [], Hooks(), Index(), Invalid(), InvalidIndex()):
    probe('abs', abs, value)
    probe('int', int, value)
    probe('float', float, value)
    probe('ceil', math.ceil, value)
    probe('floor', math.floor, value)
    probe('trunc', math.trunc, value)
    probe('fabs', math.fabs, value)

probe('raised', math.floor, Raises())
probe('raised', float, Raises())
probe('huge', math.ceil, 10**400)
probe('huge', math.floor, 10**400)
probe('huge', float, 10**400)
probe('huge', math.fabs, 10**400)
print(events)
print(list(range(Index())), list(range(True)), list(range(5, 1, -2)))
print((b'x' * Index()).hex(), (b'x' * False).hex())
print(round(1.25, Hooks()), round(2.5), round(-3.5))
print(events)
for text in (b' -1_2 ', b'2.25', b'\xff', bytearray(b'123')):
    probe('byte-int', int, text)
    probe('byte-float', float, text)
for count in (1.0, '1', None, InvalidIndex()):
    probe('range', range, count)
    probe('repeat', lambda n: b'x' * n, count)
wide = 10**40
print(list(range(wide, wide + 3)), list(range(-wide, -wide - 3, -1)))
print(round(-0.25), type(round(-0.25)).__name__, round(wide))
