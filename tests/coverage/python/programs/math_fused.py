# Covers: stdlib.math.fma
from math import fma, inf, nan, isnan, copysign


class Real:
    def __float__(self):
        return 0.1


for x, y, z in [(2, 3, 4), (Real(), 10, -1), (134217729., 134217727., -18014398509481984.),
                (134217729., 67108865., 2.0**-1000), (134217729., 67108865., -2.0**-1000),
                (1e308, 2, -1e308), (1e308, 2, -inf), (5e-324, -0.5, 0.0),
                (0.0, -1, -0.0), (2.0**-1022, 0.5000000000000001, 5e-324),
                (inf, 0, nan), (-inf, 1, -inf), (nan, 1, 0)]:
    value = fma(x, y, z)
    print(type(value) is float, 'nan' if isnan(value) else (format(value, '.17g'), copysign(1, value)))
for args in [(1e308, 2, 1), (inf, 0, 1), (inf, 1, -inf), ('2', 3, 4), (1, 2)]:
    try:
        fma(*args)
    except (ValueError, OverflowError, TypeError) as exc:
        print(type(exc).__name__, str(exc))
