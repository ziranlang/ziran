# Covers: stdlib.math
import math

for x in [0, True, -1.5, math.inf, -math.inf, math.nan, math.tau]:
    print(math.isfinite(x), math.isnan(x), math.isinf(x))
class Numeric:
    def __float__(self):
        return math.inf
print(math.isinf(Numeric()))
for x in ['1', None, 1j]:
    try:
        math.isfinite(x)
    except TypeError as e:
        print(str(e))
