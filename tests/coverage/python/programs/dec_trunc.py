# Covers: stdlib.math stdlib.decimal stdlib.fractions
from decimal import Decimal
from fractions import Fraction
from math import trunc

class Custom:
    def __trunc__(self):
        return 'custom result'

for x in [True, 42, 10**70, -0.3, 4.9, Decimal('100000000000007.9999'), Fraction(-3, 2), Custom(), None, '4', float('nan'), float('inf')]:
    try:
        print(trunc(x))
    except (TypeError, ValueError, OverflowError) as e:
        print(type(e).__name__, str(e))
