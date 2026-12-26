# Covers: stdlib.math stdlib.math.acos stdlib.math.acosh stdlib.math.asin stdlib.math.asinh stdlib.math.atan stdlib.math.atan2 stdlib.math.atanh stdlib.math.cbrt stdlib.math.ceil stdlib.math.comb stdlib.math.copysign stdlib.math.cos stdlib.math.cosh stdlib.math.degrees stdlib.math.dist stdlib.math.e stdlib.math.exp stdlib.math.exp2 stdlib.math.expm1 stdlib.math.fabs stdlib.math.factorial stdlib.math.floor stdlib.math.fmod stdlib.math.frexp stdlib.math.fsum stdlib.math.gcd stdlib.math.hypot stdlib.math.inf stdlib.math.isclose stdlib.math.isfinite stdlib.math.isinf stdlib.math.isnan stdlib.math.isqrt stdlib.math.lcm stdlib.math.ldexp stdlib.math.log stdlib.math.log10 stdlib.math.log1p stdlib.math.log2 stdlib.math.modf stdlib.math.nan stdlib.math.nextafter stdlib.math.perm stdlib.math.pi stdlib.math.pow stdlib.math.prod stdlib.math.radians stdlib.math.remainder stdlib.math.sin stdlib.math.sinh stdlib.math.sqrt stdlib.math.tan stdlib.math.tanh stdlib.math.tau stdlib.math.trunc stdlib.math.ulp
import math


def show(*values):
    print(*(format(x, '.12g') for x in values))


for x in (-0.75, 0.25, 0.625):
    print(math.floor(x), math.ceil(x), math.trunc(x), math.modf(x))
    show(math.fabs(x), math.sqrt(x + 1), math.cbrt(x), math.pow(x, 3), math.copysign(3, x))
    show(math.log1p(x), math.exp(x), math.expm1(x), math.exp2(x), math.log(1 + x),
         math.log10(2 + x), math.log2(1 + x))
    show(math.sin(x), math.cos(x), math.tan(x), math.asin(x), math.acos(x),
         math.atan(x), math.atan2(x, -1), math.degrees(x), math.radians(x))
    show(math.sinh(x), math.cosh(x), math.tanh(x), math.asinh(x), math.acosh(2 + x), math.atanh(x))
    mantissa, exponent = math.frexp(x)
    print(mantissa, exponent, math.ldexp(mantissa, exponent), math.isclose(math.sin(math.asin(x)), x))
    print(math.nextafter(x, math.inf) - x == math.ulp(x), math.ulp(x) > 0)

for x in (7.5, -7.5, 6.0):
    print(math.fmod(x, 2), math.remainder(x, 2), math.hypot(x, 10), math.dist((x, 0), (0, 10)))
print(math.isinf(-math.inf), math.isnan(math.nan), math.isfinite(math.tau))
show(math.pi, math.e, math.tau)
print(math.fsum([1.0e16, 1, -1.0e16]), math.prod([3, 4, 5], start=2))
print(math.factorial(19), math.perm(12, 3), math.comb(12, 3), math.isqrt(123456789))
print(math.gcd(-48, 72, 60), math.lcm(5, 6, 8))
