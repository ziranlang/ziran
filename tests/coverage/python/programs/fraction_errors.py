# Covers: stdlib.fractions
from fractions import Fraction

for bad in ('', '2/3/4', '1 / -2', '.', '3__4', '1e', '1.0/3', '1 2', None, [1, 2]):
    try:
        print(Fraction(bad))
    except (TypeError, ValueError) as error:
        print(type(error).__name__, str(error))
for make in (lambda: Fraction(3, 0), lambda: Fraction('1/0'), lambda: Fraction(1.5, 2), lambda: Fraction(3, 4) / 0, lambda: Fraction(5).limit_denominator(0)):
    try:
        print(make())
    except (TypeError, ValueError, ZeroDivisionError) as error:
        print(type(error).__name__, str(error))
