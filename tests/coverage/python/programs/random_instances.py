# Covers: stdlib.random.Random.VERSION
# Calls: stdlib.random.Random.betavariate stdlib.random.Random.binomialvariate stdlib.random.Random.choices stdlib.random.Random.expovariate stdlib.random.Random.gammavariate stdlib.random.Random.gauss stdlib.random.Random.getstate stdlib.random.Random.lognormvariate stdlib.random.Random.normalvariate stdlib.random.Random.paretovariate stdlib.random.Random.randint stdlib.random.Random.randrange stdlib.random.Random.sample stdlib.random.Random.seed stdlib.random.Random.setstate stdlib.random.Random.shuffle stdlib.random.Random.triangular stdlib.random.Random.uniform stdlib.random.Random.vonmisesvariate stdlib.random.Random.weibullvariate
import random

print(random.Random.VERSION)
g = random.Random(1931)
print(g.seed(12345), g.randrange(13, 90, 3), g.randint(-20, 17))
print(g.choices('abc', [1, 4, 2], k=7), g.sample(['red', 'blue', 'cyan', 'grey'], k=3))
items = list(range(10))
print(g.shuffle(items), items)
print(round(g.gauss(2, 3), 8))
state = g.getstate()
print(state[0], len(state[1]), round(state[2], 8))
print(round(g.gauss(2, 3), 8), g.randrange(1000))
print(g.setstate(state), round(g.gauss(2, 3), 8), g.randrange(1000))
print(round(g.uniform(1, 5), 8), round(g.triangular(2, 6, 4), 8))
print(round(g.normalvariate(0, 1), 8), round(g.lognormvariate(0, 1), 8))
print(round(g.gammavariate(1.5, 2.25), 8), round(g.betavariate(2, 3), 8))
print(round(g.expovariate(0.5), 8), round(g.vonmisesvariate(3.0, 4.0), 8))
print(g.binomialvariate(26, 0.4), round(g.paretovariate(2), 8), round(g.weibullvariate(1, 1.5), 8))
