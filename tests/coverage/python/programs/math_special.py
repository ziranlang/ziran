# Covers: stdlib.math.erf stdlib.math.erfc stdlib.math.gamma stdlib.math.lgamma
import math


def show(func, value):
    try:
        result = func(value)
        print(type(result) is float, format(result, '.12g'))
    except (ValueError, OverflowError, TypeError) as exc:
        print(type(exc).__name__, str(exc))


for function in (math.erf, math.erfc, math.gamma, math.lgamma):
    for number in (-math.inf, -25.5, -7.25, -2., -1.5, -0.5, -0., 0., 0.125, 0.5, 1., 1.5,
                   2., 4.5, 6., 10., 17., 26., 31.25, 170., 172., math.inf, math.nan, '0'):
        show(function, number)
    try:
        function(x=3.0)
    except TypeError as exc:
        print(str(exc))

# Adjacent binary64 inputs land on opposite sides of a gamma pole.
for pole in (-1., -2., -7., -12.):
    for direction in (math.inf, -math.inf):
        x = math.nextafter(pole, direction)
        show(math.gamma, x)
        show(math.lgamma, x)
for tiny in (5e-324, -5e-324):
    show(math.gamma, tiny)
    show(math.lgamma, tiny)
