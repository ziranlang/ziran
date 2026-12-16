# Covers: stdlib._statistics
import _statistics as stats
from math import isnan

class Real:
    def __float__(self):
        return 0.5

class Integer:
    def __index__(self):
        return 2

print(stats.__name__)
print(stats._normal_dist_inv_cdf(Real(), Integer(), True) == 2)
for args in [(), (0.2, 0), (1, 2, 3, 4), (None, None, None)]:
    try:
        stats._normal_dist_inv_cdf(*args)
    except TypeError as e:
        print(str(e))
try:
    print(isnan(stats._normal_dist_inv_cdf(float('nan'), 1, 1)))
except ValueError as error:
    print(str(error))
