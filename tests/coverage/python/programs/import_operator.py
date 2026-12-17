# Covers: stdlib.operator stdlib._operator stdlib._functools
import operator
from _operator import itemgetter
from _functools import reduce

print(reduce(operator.mul, [3, 4, 5]), operator.add('hello', ' ZX'))
print(operator.floordiv(-7, 3), operator.mod(-7, 3), operator.pow(2, 8))
print(itemgetter(1, -1)('abcdef'), operator.getitem({'key': 23}, 'key'))
try:
    operator.truediv(1, 0)
except ZeroDivisionError:
    print('division by zero')
print(operator.add(1.5, 2.25), operator.mul(2.5, 2), operator.neg(1.5), operator.truediv(3.0, 2), operator.lt(0.5, 1))
print(operator.abs(-2.5), operator.floordiv(7.5, 2), operator.mul(0, -3), operator.neg(0), operator.pow(2, -1), operator.sub(2.0, 2.0))
for operation in (lambda: operator.floordiv(1, 0), lambda: operator.mod(1, 0), lambda: operator.floordiv(1.5, 0),
                  lambda: operator.mod(1, 0.0), lambda: operator.truediv(1.0, 0), lambda: operator.pow(0, -1)):
    try:
        operation()
    except ZeroDivisionError as error:
        print(error)
