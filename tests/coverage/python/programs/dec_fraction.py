# Covers: stdlib.decimal stdlib.fractions stdlib.numbers stdlib.decimal.Decimal.from_float stdlib.fractions.Fraction.from_decimal stdlib.numbers.Number stdlib.numbers.Real
# Calls: stdlib.decimal.Decimal.as_integer_ratio stdlib.decimal.Decimal.conjugate
from decimal import Decimal as D
from fractions import Fraction as F
from math import floor, ceil, trunc
from numbers import Number, Real

for x in [D('0.10'), D('2.375'), D('-2.95'), D('12E+8'), D('0.0000'), D.from_float(0.1), D.from_float(0.625)]:
    y = F(x)
    print(x, x.as_integer_ratio(), y, F.from_decimal(x), hash(x) == hash(y), x == y, y == x)
    print(x < F(1, 5), F(1, 5) > x, x == 0.1, float(x) == float(y), int(x), floor(x), ceil(x), trunc(x))
    print(isinstance(x, Number), isinstance(x, Real), bool(x), x.real, x.imag, x.conjugate())
print(F.from_decimal(3))
