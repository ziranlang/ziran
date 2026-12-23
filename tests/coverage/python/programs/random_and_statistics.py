# Covers: stdlib.random
import random as r, statistics as s
def t(n, f):
    try: print(n, f())
    except Exception as e: print(n, type(e).__name__, e)
r.seed(5)
t(1, lambda: (r.random(), r.randint(1, 6), r.randrange(10), r.randrange(2, 20, 3), r.uniform(1, 2), r.gauss(0, 1), r.choice([1.0, 2]), r.sample(range(20), 4), r.choices('abc', k=4), r.choices([1, 2], weights=[1, 3], k=5), r.getrandbits(8), r.expovariate(1), r.betavariate(1, 2), r.triangular(0, 1), r.normalvariate(0, 1)))
l = [1, 2, 3, 4, 5]; r.shuffle(l); t(2, lambda: l)
t(3, lambda: r.randint(5, 1)); t(4, lambda: r.randrange(0)); t(5, lambda: r.randrange(5, 1)); t(6, lambda: r.randint(1, 2.0)); t(7, lambda: r.randrange(5, 1, 2)); t(8, lambda: r.randrange(1, 5, 0)); t(9, lambda: r.uniform(2, 2)); t(10, lambda: r.choice([])); t(11, lambda: r.sample([1], 2)); t(12, lambda: r.getrandbits(100) >= 0); t(13, lambda: r.randint(0, 2**60) >= 0); t(14, lambda: r.Random(3).random()); t(15, lambda: r.sample({1, 2}, 1)); t(16, lambda: r.choices([], k=1)); t(17, lambda: r.choice('abc')); t(18, lambda: r.choice((1, 2))); t(19, lambda: r.randrange(True));
t(30, lambda: s.median([])); t(31, lambda: s.mean([])); t(32, lambda: s.mode([])); t(33, lambda: s.stdev([1])); t(34, lambda: s.pstdev([])); t(35, lambda: s.fmean([])); t(36, lambda: s.quantiles([1])); t(37, lambda: s.quantiles([1, 2], n=0)); t(38, lambda: s.linear_regression([1], [2])); t(39, lambda: s.linear_regression([1, 2], [2])); t(40, lambda: s.linear_regression([1, 1], [2, 3])); t(41, lambda: s.linear_regression([1, 2], [2, 4], proportional=True)); t(42, lambda: s.correlation([1, 1], [2, 3])); t(43, lambda: s.covariance([1], [1])); t(44, lambda: s.geometric_mean([0])); t(45, lambda: s.harmonic_mean([0, 1])); t(46, lambda: s.harmonic_mean([-1])); t(47, lambda: s.quantiles([1, 2, 3], n=4, method='inclusive')); t(48, lambda: s.median_grouped([1, 2, 2, 3])); t(49, lambda: s.fmean([1, 2], [3, 1]))
n = s.NormalDist(1, 2); m = s.NormalDist(3, 4)
t(50, lambda: (n + m, n - m, n * 2, 2 * n, n / 2, 1 + n, 1 - n, -n, +n, n == s.NormalDist(1.0, 2), n != m, n.pdf(1), n.cdf(1), n.zscore(2), n.inv_cdf(0.5), n.mean, type(n), isinstance(n, s.NormalDist), s.NormalDist.from_samples([1, 2, 3])))
t(51, lambda: s.NormalDist(1, -1)); t(52, lambda: s.NormalDist().cdf(2)); f = s.linear_regression([1, 2], [2, 4]); a, b = f; t(53, lambda: (a, b, f.slope, f[1], f == (2.0, 0.0), len(f)))
t(55, lambda: s.mode('aabb')); t(56, lambda: s.median(x for x in [3, 1])); t(57, lambda: s.mean([True, 2])); t(58, lambda: s.variance([1, 2, 3, 4], 2.5)); t(59, lambda: s.mean([0.1] * 3)); t(60, lambda: s.pvariance([1, 2, 3, 4])); t(61, lambda: s.mean([1, 2]))
from fractions import Fraction as F
t(62, lambda: (s.mean([F(1, 2), F(1, 3)])))
