# Covers: stdlib.cmath
import cmath as c

for fn in (lambda: c.sqrt(), lambda: c.sqrt(1, 2), lambda: c.sqrt(z=1),
           lambda: c.log(), lambda: c.log(1, 2, 3), lambda: c.rect(1),
           lambda: c.isclose(1, 2, 3), lambda: c.isclose(1), lambda: c.isclose(),
           lambda: c.isclose(1, 2, extra=3), lambda: c.isclose(1, 2, a=3)):
    try:
        print(fn())
    except TypeError as error:
        print(str(error))
