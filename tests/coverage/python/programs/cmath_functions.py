# Covers: stdlib.cmath
import cmath as c

for z in (0.3 + 0.4j, -0.75 + 0.5j, 0.25 - 0.1j):
    for fn in (c.sin, c.cos, c.tan, c.sinh, c.cosh, c.tanh, c.asin, c.acos,
               c.atan, c.asinh, c.acosh, c.atanh, c.exp, c.log, c.log10, c.sqrt):
        v = fn(z)
        print(f'{v.real:.10f}', f'{v.imag:.10f}')
    print(c.isclose(c.rect(*c.polar(z)), z), c.isclose(c.exp(c.log(z)), z))
print(c.log(8, 2), c.log10(100), c.log(1j, -1))
