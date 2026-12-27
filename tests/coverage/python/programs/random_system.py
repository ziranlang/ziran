# Covers: stdlib.random.SystemRandom stdlib.random.SystemRandom.VERSION
# Calls: stdlib.random.SystemRandom.betavariate stdlib.random.SystemRandom.binomialvariate stdlib.random.SystemRandom.choice stdlib.random.SystemRandom.choices stdlib.random.SystemRandom.expovariate stdlib.random.SystemRandom.gammavariate stdlib.random.SystemRandom.gauss stdlib.random.SystemRandom.getstate stdlib.random.SystemRandom.lognormvariate stdlib.random.SystemRandom.normalvariate stdlib.random.SystemRandom.paretovariate stdlib.random.SystemRandom.randint stdlib.random.SystemRandom.random stdlib.random.SystemRandom.randrange stdlib.random.SystemRandom.sample stdlib.random.SystemRandom.shuffle stdlib.random.SystemRandom.triangular stdlib.random.SystemRandom.uniform stdlib.random.SystemRandom.vonmisesvariate stdlib.random.SystemRandom.weibullvariate
import random

rng = random.SystemRandom()
print(random.SystemRandom.VERSION, 0 <= rng.random() < 1)
print(rng.randint(0, 10) in range(11), rng.randrange(8, 40, 3) in range(8, 40, 3))
print(rng.choice('xyz') in 'xyz', len(rng.choices([1, 2, 3], weights=[1, 2, 3], k=5)))
values = list(range(12))
print(rng.shuffle(values), sorted(values), len(set(rng.sample(values, k=8))))
print(1 <= rng.uniform(1, 2) <= 2, 2 <= rng.triangular(2, 3) <= 3)
print(0 <= rng.betavariate(1, 2) <= 1, rng.gammavariate(3, 1) >= 0)
print(0 <= rng.binomialvariate(12, 0.3) <= 12, rng.expovariate(1) >= 0)
print(rng.gauss(1, 0), rng.normalvariate(2, 0), rng.lognormvariate(0, 0))
print(rng.paretovariate(2) >= 1, rng.weibullvariate(2, 1) >= 0, 0 <= rng.vonmisesvariate(1, 0) <= 6.29)
try:
    rng.getstate()
except NotImplementedError as error:
    print(str(error))
try:
    rng.setstate(None)
except NotImplementedError as error:
    print(str(error))
