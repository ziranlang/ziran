# Covers: stdlib.secrets.SystemRandom stdlib.secrets.SystemRandom.VERSION
# Calls: stdlib.secrets.SystemRandom.betavariate stdlib.secrets.SystemRandom.binomialvariate stdlib.secrets.SystemRandom.choice stdlib.secrets.SystemRandom.choices stdlib.secrets.SystemRandom.expovariate stdlib.secrets.SystemRandom.gammavariate stdlib.secrets.SystemRandom.gauss stdlib.secrets.SystemRandom.getrandbits stdlib.secrets.SystemRandom.getstate stdlib.secrets.SystemRandom.lognormvariate stdlib.secrets.SystemRandom.normalvariate stdlib.secrets.SystemRandom.paretovariate stdlib.secrets.SystemRandom.randbytes stdlib.secrets.SystemRandom.randint stdlib.secrets.SystemRandom.random stdlib.secrets.SystemRandom.randrange stdlib.secrets.SystemRandom.sample stdlib.secrets.SystemRandom.seed stdlib.secrets.SystemRandom.setstate stdlib.secrets.SystemRandom.shuffle stdlib.secrets.SystemRandom.triangular stdlib.secrets.SystemRandom.uniform stdlib.secrets.SystemRandom.vonmisesvariate stdlib.secrets.SystemRandom.weibullvariate
import secrets

source = secrets.SystemRandom()
print(secrets.SystemRandom.VERSION, source.seed(31))
for bits in (0, 1, 7, 16, 30, 65, 128):
    print(0 <= source.getrandbits(bits) < 2 ** bits, len(source.randbytes(bits)))
print(0 <= source.random() < 1, source.randrange(5, 30, 2) in range(5, 30, 2))
print(source.choice('abc') in 'abc', 2 <= source.randint(2, 4) <= 4)
print(source.choices(['x', 'y'], weights=[0, 1], k=4))
items = list(range(8))
print(source.shuffle(items), sorted(items), sorted(source.sample(items, 8)))
print(2 <= source.uniform(2, 6) <= 6, 1 <= source.triangular(1, 3) <= 3)
print(source.normalvariate(7, 0), source.gauss(4, 0), source.lognormvariate(0, 0))
print(source.gammavariate(2, 1) >= 0, 0 <= source.betavariate(1, 2) <= 1)
print(source.expovariate(2) >= 0, 0 <= source.binomialvariate(12, 0.7) <= 12)
print(source.paretovariate(3) >= 1, source.weibullvariate(2, 2) >= 0)
print(0 <= source.vonmisesvariate(2, 0) <= 6.29)
try:
    source.getstate()
except NotImplementedError as error:
    print(str(error))
try:
    source.setstate(None)
except NotImplementedError as error:
    print(str(error))
