# Covers: stdlib.fractions stdlib.numbers.Rational
# Calls: stdlib.fractions.Fraction.as_integer_ratio stdlib.fractions.Fraction.is_integer
import fractions
from fractions import *
from numbers import Rational, Number

print(fractions.__all__, Fraction.__name__, Fraction.__module__)
print(issubclass(Fraction, Rational), isinstance(Fraction(), Number))
for x in (' -6 / 8 ', '3_200/1_600', '0.125', '-.01e+3', '1.4_5e-2', '+12.', '33', 0.1, True, Fraction(1, 7)):
    q = Fraction(x)
    print(q, repr(q), q.as_integer_ratio(), q.is_integer(), bool(q))
print(Fraction(numerator=6, denominator=-10), Fraction(Fraction(1, 3), Fraction(-2, 5)))
print(Fraction.from_float(-1.25), Fraction.from_float(0.1))
