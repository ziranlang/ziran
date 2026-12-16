# Covers: stdlib._statistics
from _statistics import _normal_dist_inv_cdf as quantile
from statistics import NormalDist

for mu, sigma in [(0, 1), (12, 2.5), (-3, 0), (4, -2)]:
    for p in [0.00001, 0.1, 0.5, 0.975, 0.99999]:
        x = quantile(p, mu, sigma)
        print(f'{x:.9f}', sigma < 0 or abs(x - NormalDist(mu, sigma).inv_cdf(p)) < 1e-10)
for call in [lambda: quantile(0, 1, 2), lambda: quantile(1, 1, 2),
             lambda: quantile(-1, 1, 2), lambda: quantile('0.1', 0, 1),
             lambda: quantile(p=0.1, mu=1, sigma=1)]:
    try:
        print(call())
    except (TypeError, ValueError) as error:
        print(type(error).__name__, str(error))
