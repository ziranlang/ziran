# Covers: stdlib.cmath stdlib.cmath.infj stdlib.cmath.nanj stdlib.cmath.inf stdlib.cmath.nan stdlib.cmath.isinf stdlib.cmath.isfinite stdlib.cmath.isnan stdlib.cmath.phase stdlib.cmath.sqrt stdlib.cmath.log stdlib.cmath.isclose
import cmath as c

for z in (complex(-4, -0.0), complex(-4, 0.0), complex(4, -0.0), complex(-0.0, -0.0)):
    print(z, c.sqrt(z), c.phase(z), c.phase(c.sqrt(z)))
for z in (c.infj, c.nanj, complex(c.inf, c.nan), complex(c.nan, c.inf), complex(-c.inf, 0)):
    print(z, c.isinf(z), c.isfinite(z), c.isnan(z), c.sqrt(z), c.isclose(z, z))
for z in (complex(1e308, 1e308), complex(1e-300, 1e-300)):
    print(c.isfinite(c.sqrt(z)), c.isfinite(c.log(z)), c.isclose(c.sqrt(z) * c.sqrt(z), z))
