# Covers: stdlib.cmath stdlib.cmath.pi stdlib.cmath.tau stdlib.cmath.e
import cmath
from cmath import *

print(cmath.__name__, hasattr(cmath, '__all__'), pi, e, tau)
print(cmath.pi == pi, cmath.e == e, cmath.tau == tau, cmath.tau == 2 * cmath.pi)
print(sqrt(-9), sqrt(complex(-9, -0.0)), sqrt(3 + 4j))
print(phase(-1), phase(complex(-1, -0.0)), polar(3 + 4j))
print(isclose(rect(2, pi / 2), 2j), isclose(exp(pi * 1j), -1))
print(isinf(infj), isnan(nanj), isfinite(nan), isfinite(inf), isfinite(0))
