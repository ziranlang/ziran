# Covers: stdlib.fractions
from fractions import Fraction as F
from copy import copy, deepcopy

class Portion(F):
    pass

q = F('٣/٤')
print(q, F('１２.５e２'), Portion(3, 4), repr(Portion(2, 3)))
print(q == Portion(3, 4), isinstance(Portion(1, 3), F))
print(copy(q) is q, deepcopy(q) is q, q.__reduce__())
print(min(F(-1, 3), F(1, 2)), max(F(3, 2), F(7, 5)), 2**F(-2))
print(complex(q), q + 1j, 1j + q)
for name in ('numerator', 'denominator', 'real', 'imag'):
    try:
        setattr(q, name, 2)
    except AttributeError as exc:
        print(str(exc))
print(q, q.real, q.imag)
