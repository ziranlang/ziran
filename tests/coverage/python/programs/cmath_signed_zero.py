# Covers: stdlib.cmath
import cmath

for v in (-0.0, complex(1, -0.0).imag, cmath.phase(complex(4, -0.0)), 0, -1, 42):
    print(type(v).__name__, str(v), repr(v), (v,), complex(1, v))
print(cmath.polar(complex(2, -0.0)), cmath.polar(complex(-2, -0.0)))
print(cmath.asin(complex(cmath.inf, cmath.nan)), cmath.asinh(complex(cmath.nan, cmath.inf)))
print(cmath.cos(complex(-0.0, cmath.nan)), cmath.cosh(complex(cmath.nan, -0.0)))
