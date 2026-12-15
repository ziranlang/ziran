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
