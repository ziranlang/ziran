# Covers: stdlib.math.sumprod
from math import sumprod
from fractions import Fraction
from decimal import Decimal

for p, q in [([], []), ([True, False], [4, 5]), ([2**80, 1], [2**80, 1]),
             ([1e16, 1., -1e16], [1, 1, 1]), ([1e16, 1, -1e16], [1, 1, 1]),
             ([0.1, -1.], [10., 1.]), ([134217729., -18014398509481984.], [134217727., 1.]),
             ([1e308, -1e308], [2., 2.]), ([1e308, 1e308, -1e308], [1., 1., 1.]),
             ([1e-100, -3., 4.], [1e-100, 4., 3.]), ([1, 2., 3.], [1, 4., 7.]),
             ([1+2j, 3], [4, 1j]), ([Fraction(2, 5), 3], [5, Fraction(1, 7)]),
             ([Decimal('1.25'), Decimal('0.5')], [2, 3])]:
    value = sumprod(iter(p), iter(q))
    print(type(value).__name__, format(value, '.17g') if type(value) is float else str(value))
print(sumprod((n ** 2 for n in range(7)), range(7)))
for p, q in [([1, 2], []), ([1.5], [2., 3., 4.]), (['a'], [2])]:
    left, right = iter(p), iter(q)
    try:
        sumprod(left, right)
    except (ValueError, TypeError) as exc:
        print(type(exc).__name__, str(exc), list(left), list(right))
