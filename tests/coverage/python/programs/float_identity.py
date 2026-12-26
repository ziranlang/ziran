# Covers: builtin.float stdlib._opcode
# Calls: stdlib.datetime.timedelta stdlib.json.dumps stdlib.pickle.dumps stdlib.plistlib.dumps stdlib.plistlib.loads
import _opcode
import statistics
import datetime
import math
import struct
import pickle
import plistlib
import json
from array import array
from fractions import Fraction
from decimal import Decimal

class FloatIndex:
    def __index__(self): return 83.0

class FloatOperand:
    def __index__(self): return 1.0

class FloatResult:
    def __float__(self): return 1.0

class BadFloatResult:
    def __float__(self): return 1

for name, call in [
    ('opcode', lambda: _opcode.is_valid(83.0)),
    ('opcode-minus-zero', lambda: _opcode.is_valid(-0.0)),
    ('effect', lambda: _opcode.stack_effect(83.0)),
    ('operand', lambda: _opcode.stack_effect(83, 1.0)),
    ('index', lambda: _opcode.is_valid(FloatIndex())),
    ('operand-index', lambda: _opcode.stack_effect(83, FloatOperand())),
    ('string-int', lambda: int('5.0')),
    ('bad-float', lambda: float(BadFloatResult())),
    ('float-index', lambda: float(FloatIndex())),
]:
    try:
        print(name, 'accepted', call())
    except (TypeError, ValueError, OverflowError) as error:
        print(name, type(error).__name__)

values = [
    83, 83.0, float(83), float('83'), 83 / 1, 83.0 + 0, -83.0,
    0.0, -0.0, 1.0 - 1.0, 2.0 * 3, 4.0 // 2, 4.0 % 2,
    2 ** -1, 4 ** -1, abs(-1.0), round(1.0), round(1.0, 0),
    float(FloatResult()), float(Fraction(1, 1)), float(Decimal(1)),
    math.sin(0), math.cos(0), math.sqrt(1), math.log(1), math.exp(0),
    math.pow(1, 2), math.fabs(0), math.floor(1.0), math.trunc(1.0),
    statistics.fmean([1, 1]), statistics.pstdev([1, 1]), statistics.mean([1, 1]),
    statistics.mean([1.0, 1.0]), statistics.pvariance([1.0, 1.0]),
    datetime.timedelta(seconds=1).total_seconds(),
    datetime.timedelta(seconds=2) / datetime.timedelta(seconds=1),
    array('f', [1])[0], array('d', [0])[0],
    struct.unpack('d', struct.pack('d', 1.0))[0],
    pickle.loads(pickle.dumps(1.0)),
    plistlib.loads(plistlib.dumps(1.0)),
]
for value in values:
    print('value', type(value).__name__, isinstance(value, int), isinstance(value, float), str(value), repr(value), bool(value))
    if isinstance(value, float):
        try:
            _opcode.is_valid(value)
            print('integer-api accepted')
        except TypeError:
            print('integer-api TypeError')

for value in [0.0, 1.0, -1.0, 9007199254740992.0]:
    print('numeric', value == int(value), hash(value) == hash(int(value)))
    mapping = {value: 'float', int(value): 'int'}
    print('dictionary', len(mapping), mapping[value], type(next(iter(mapping))).__name__)
    items = {value, int(value)}
    print('set', len(items), value in items, int(value) in items, type(next(iter(items))).__name__)
    items.discard(int(value))
    print('removed', len(items))
print('sets', len(set([1.0, 1, True])), len({x for x in [1.0, 1, True]}), len(frozenset([1.0, 1, True])))
print('json', json.dumps([1.0, 0.0, 1, -0.0]))
print('formats', f'{1.0:.2f}')
print('delta', (datetime.timedelta(seconds=1) * 2.0).total_seconds())

a = float('nan')
b = float('nan')
print('nan-identity', a == a, a is a, float(a) is a)
print('nan-keys', len({a, b}), len({a, a}), len({a: 1, b: 2}), {a: 1}[a])
print('zero-keys', len({-0.0, 0}), repr(next(iter({-0.0, 0}))),
      len({-0.0: 'first', 0: 'second'}), repr(next(iter({-0.0: 'first', 0: 'second'}))))
for text in ['1.25', 'inf', '-inf']:
    first = float(text)
    second = float(text)
    print('float-identity', text, first is second, float(first) is first)

for call in [lambda: statistics.mean([1, 2]),
             lambda: statistics.pvariance([1, 2]),
             lambda: statistics.variance([1, 2]),
             lambda: statistics.fmean([1, 1]),
             lambda: datetime.timedelta(seconds=1).total_seconds()]:
    first = call()
    second = call()
    print('api-float-identity', type(first).__name__, first is second, float(first) is first)

# A code object reuses literal constants; runtime conversions remain distinct.
def literal_float():
    return 1.25

def literal_negative_zero():
    return -0.0

literal_values = []
for i in range(3):
    literal_values.append(1.25)
print('literal-identity', literal_float() is literal_float(),
      literal_negative_zero() is literal_negative_zero(),
      literal_values[0] is literal_values[2])
print('literal-zero-sign', repr(literal_negative_zero()))
print('nan-hash-identity', hash(a) == hash(a), hash(a) == hash(b))

original = [1.0, 2.0, 4.0, 8.0]
saved = original.copy()
print('statistics-input-preserved', statistics.covariance(original, original),
      original == saved, type(original[0]).__name__)
