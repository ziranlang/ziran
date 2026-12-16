# Covers: stdlib.numbers
import numbers
from numbers import *
from abc import ABCMeta

print(numbers.__all__)
for cls in (Number, Complex, Real, Rational, Integral):
    print(cls, cls.__base__, type(cls) is ABCMeta, len(cls.__abstractmethods__))
    print([issubclass(t, cls) for t in (bool, int, float, complex, str, Integral, Real)])
    print([isinstance(x, cls) for x in (False, 2, 2.5, 1j, '123', None)])

@Rational.register
class Ratio:
    pass

print(isinstance(Ratio(), Real), issubclass(Ratio, Number), issubclass(Ratio, Integral))
