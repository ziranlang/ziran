# Covers: stdlib.math stdlib.math.log stdlib.math.sqrt stdlib.math.exp stdlib.math.pow stdlib.math.sin stdlib.math.cos
import math
from math import log


def show(name, call):
    try:
        print(name, repr(call()))
    except (ValueError, OverflowError, ZeroDivisionError, TypeError) as error:
        print(name, type(error).__name__, error)


show("log", lambda: [log(8, 2), math.log(9, 3), log(1), log(math.inf)])
show("value", lambda: (lambda function: function(8, 2))(math.log))
for number, base in [(0, 2), (-1, 2), (8, 0), (8, -1), (8, 1), (8, None)]:
    show("log " + repr(number) + " " + repr(base), lambda: log(number, base))
show("log none", lambda: math.log())
show("log three", lambda: math.log(1, 2, 3))
for number in [-1, -math.inf, math.nan]:
    show("sqrt " + repr(number), lambda: math.sqrt(number))
show("log zero", lambda: math.log(0))
show("sin", lambda: math.sin(math.inf))
show("cos", lambda: math.cos(-math.inf))
show("exp", lambda: math.exp(1000))
for left, right in [(0, -1), (-8, 0.5), (1e200, 2), (1, math.nan), (-1, math.inf), (0, -math.inf), (2, 0.5)]:
    show("pow " + repr(left) + " " + repr(right), lambda: math.pow(left, right))
