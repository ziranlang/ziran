# Covers: stdlib.cmath
import cmath
from cmath import *

print(cmath.__name__, hasattr(cmath, '__all__'), pi, e, tau)
print(sqrt(-9), sqrt(complex(-9, -0.0)), sqrt(3 + 4j))
print(phase(-1), phase(complex(-1, -0.0)), polar(3 + 4j))
print(isclose(rect(2, pi / 2), 2j), isclose(exp(pi * 1j), -1))
print(isinf(infj), isnan(nanj), isfinite(nan), isfinite(inf), isfinite(0))
