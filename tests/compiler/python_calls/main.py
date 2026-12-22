import asyncio
from decimal import Decimal
import package as m
from package import kind, Point
from helper import add

INF = float('inf')
for value, text in ((2.5, 'number 2.5'), (2.0, 'number 2'), (3, 'number 3'), (-0.0, '-0'),
                    (float('nan'), 'number NaN'), (INF, 'number Infinity')):
    alias, tools = m.kind, m.Tools.kind
    point = m.make(1.0)
    bound = point.add
    assert m.kind(value) == text
    assert kind(value) == text
    assert alias(value) == text
    assert m.Tools.kind(value) == text
    assert tools(value) == text
    assert m.Tools.deep.kind(value) == text
    assert m.Point.kind(value) == text
    assert Point.kind(value) == text
    assert list(map(m.kind, [value])) == [text]
    assert m.kind(*[value]) == text
    assert m.optional(value) == text + ', undefined undefined'
    assert m.optional(1, value) == 'number 1, ' + text
    assert m.rest(value, value) == text + ', ' + text
    assert m.last([1, value]) == text
    assert m.last((1, value)) == text
    assert m.nested([[m.record(value)]]) == text
    assert m.entry({'k': value}, 'k') == text
    assert m.result(lambda two: value) == text
    record = m.record(1)
    record.x = value
    assert m.field(record) == text
    record['x'] = value
    assert m.field(record) == text

for made in (m.Point(1.0), Point(1.0), m.make(1.0), m.many()[0], asyncio.run(m.later(1.0))):
    bound = made.add
    assert made.add(1.0) == 'number 2'
    assert made.add(1.5) == 'number 2.5'
    assert bound(1.0) == 'number 2'
    assert add(made, 1.0) == 'number 2'
    assert made.kind(1.0) == 'number 1'
    made.x = 2.0
    assert made.add(1) == 'number 3'
assert m.twice(0.5) == 1
assert m.native.twice(0.5) == 1
assert m.native.twice(2.0) == 4

# Aliases are one function, and a package recognizes values it saw before.
assert m.kind is kind and m.Tools.kind is m.Tools.kind
assert m.same(kind, m.kind)
assert m.result(lambda two: kind(two)) == 'string number 2'
callback, floats = (lambda x: x), [2.0]
assert m.same(callback, callback) and m.back(callback) is callback
assert m.same(floats, floats) and m.back(floats) is floats

# A package changes the list or dictionary it was given.
floats = [2.0, 4.0]
m.change(floats)
assert repr(floats) == '[3, 4.0, 9]'
plain = [1]
m.change(plain)
assert plain == [2, 9]
values = {'old': 1.0, 'stays': 2.0}
m.put(values)
assert repr(values) == "{'stays': 2.0, 'new': 5}"
floats = [2.0, 4.0]
try:
    m.fail(floats)
    assert False
except Exception as error:
    assert str(error) == 'failed'
assert repr(floats) == '[8, 4.0]'
m.keep([2.0])
assert m.stored(0) == 'number 2'

# Python or the package may change a list the package kept; both see it at the next call.
shared = [2.0, 4.0]
m.keep(shared)
shared.append(6.0)
assert m.last(shared) == 'number 6'
m.touch(1)
m.last(shared)
assert repr(shared) == '[2.0, 4.0, 6.0, 7]'
m.each(shared, lambda item: shared.append(8.0) if item == 7 else None)
assert repr(shared) == '[2.0, 4.0, 6.0, 7, 8.0]'
m.touch(1)
shared.append(9.0)
try:
    m.last(shared)
    assert False
except Exception as error:
    assert 'both changed' in str(error)
assert m.Tools.kind(True) == 'boolean true' and m.back(True) is True and m.back([False, 1.0])[0] is False

# Passing a value changes nothing about it in Python.
held = [2.0, (3.0,)]
m.last(held)
assert repr(held) == '[2.0, (3.0,)]'
ring = [1.0]
ring.append(ring)
m.back(ring)
assert ring[1] is ring
ring = [1, 'a']
ring.append(ring)
m.back(ring)
assert ring[2] is ring
assert getattr(m, 'kind')(2.0) == 'number 2'

# Results: whole numbers are ints, others floats. Division stays Python's.
assert repr(m.divide(5.0, 2)) == '2.5' and type(m.divide(5.0, 2)) is float
assert repr(m.divide(4.0, 2)) == '2' and type(m.divide(4.0, 2)) is int
assert m.divide(6.0, 2) / 2 == 1.5
assert m.back(2 ** 70) == 2 ** 70
assert m.back(True) is True and m.back(None) is None


class Money:
    def __init__(self):
        self.amount = 2.0


money, amount = Money(), Decimal('2.50')
assert m.back(money) is money and repr(money.amount) == '2.0'
assert m.back(amount) is amount and str(amount) == '2.50'


# Errors thrown by a package are plain exceptions.
def outcome(call):
    result = ''
    try:
        call()
    except ValueError:
        result = 'ValueError'
    except (KeyError, TypeError):
        result = 'KeyError or TypeError'
    except Exception as error:
        assert isinstance(error, Exception) or type(error) is str
        result = 'Exception ' + str(error)
    except BaseException as error:
        result = type(error).__name__
    finally:
        result += ' finally'
    return result


def again():
    try:
        m.fail([1])
    except Exception as error:
        kept.append(error)
        raise


def named():
    try:
        m.fail([1])
    except Exception as error:
        kept.append(error)
        raise error


def leave():
    raise SystemExit(3)


def interrupt():
    raise KeyboardInterrupt()


def five():
    raise 5


kept = []
for call, text in ((lambda: m.fail([1]), 'Exception failed'), (lambda: m.throws('plain text'), 'Exception plain text'),
                   (m.stop, 'Exception C error'), (again, 'Exception failed'), (named, 'Exception failed'),
                   (lambda: int('x'), 'ValueError'),
                   (leave, 'SystemExit'), (interrupt, 'KeyboardInterrupt'), (five, 'KeyError or TypeError')):
    assert outcome(call) == text + ' finally', text
for call in (again, named):
    try:
        call()
    except Exception as error:
        assert error is kept[-1]
print('PASS Python package calls')
