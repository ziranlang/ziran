# Covers: stdlib.random.binomialvariate stdlib.random.gammavariate stdlib.random.getstate stdlib.random.lognormvariate stdlib.random.paretovariate stdlib.random.randbytes stdlib.random.setstate stdlib.random.vonmisesvariate stdlib.random.weibullvariate
import random

random.seed(2050)
state = random.getstate()
print(state[0], len(state[1]), list(random.randbytes(13)))
print(random.setstate(state), list(random.randbytes(13)))
print(random.binomialvariate(50, 0.3), round(random.gammavariate(2, 1), 8))
print(round(random.lognormvariate(0, 2), 8), round(random.paretovariate(3), 8))
print(round(random.vonmisesvariate(1.5, 0.1), 8), round(random.weibullvariate(1, 2), 8))
