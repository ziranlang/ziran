# Covers: stdlib.fractions stdlib.fractions.Fraction.from_float
from fractions import Fraction as F

for fn in (lambda: F(0) / 0, lambda: F(1, 2) // 0, lambda: F(1, 3) % 0,
           lambda: F.from_float('1'), lambda: F.from_float(None),
           lambda: F(1, 3) + 'x', lambda: F(1, 3) < 'x', lambda: F(1, 3) / None):
    try:
        print(fn())
    except (TypeError, ZeroDivisionError) as error:
        print(type(error).__name__, str(error))
