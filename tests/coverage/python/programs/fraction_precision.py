# Covers: stdlib.fractions
from fractions import Fraction as F

for q in (F(10**400 + 1, 3 * 10**400), F(2**54 + 3, 2**54), F(1, 2**1024), F(1, 10**500)):
    print(F.from_float(float(q)).as_integer_ratio())
try:
    print(float(F(10**400, 3)))
except OverflowError as error:
    print(str(error))
