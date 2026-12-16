# Covers: stdlib.tomllib
import tomllib
import math

print(tomllib.loads('n=[0, -1, +20, 1_234, 0xDEAD_BEEF, 0o755, 0b1100_1100, 9_223_372_036_854_775_807]'))
print(tomllib.loads('v=[1.25, -0.5, +1e-2, 1_0.0_5e+1]'))
print(tomllib.loads('v=[1.0, -2e4, 1_2.3_4, inf, -inf, nan, +nan]', parse_float=lambda x: 'float=' + x))
a = tomllib.loads('a=[-inf,+inf,nan]')['a']
print(math.isinf(a[0]), a[0] < 0, math.isinf(a[1]), math.isnan(a[2]))
for convert in [lambda v: [], lambda v: {}]:
    try:
        tomllib.loads('n=2.5', parse_float=convert)
    except ValueError as error:
        print(type(error).__name__, str(error))
