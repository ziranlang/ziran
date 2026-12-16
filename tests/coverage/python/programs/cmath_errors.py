# Covers: stdlib.cmath
import cmath as c

for fn in (lambda: c.sqrt('9'), lambda: c.rect(1j, 2), lambda: c.phase(None),
           lambda: c.log(0), lambda: c.log(2, 1), lambda: c.atan(1j),
           lambda: c.atanh(-1), lambda: c.exp(1000), lambda: c.cos(1000j),
           lambda: c.rect(1, c.inf), lambda: c.isclose(1, 1, rel_tol=-1)):
    try:
        print(fn())
    except (ValueError, OverflowError, TypeError) as error:
        print(type(error).__name__, str(error))
