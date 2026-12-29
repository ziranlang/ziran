# Covers: stdlib.statistics
# Calls: stdlib.statistics.kde stdlib.statistics.kde_random
import statistics as s

for kernel in ('normal', 'gauss', 'logistic', 'sigmoid', 'rectangular', 'uniform',
               'triangular', 'parabolic', 'epanechnikov', 'quartic', 'biweight',
               'triweight', 'cosine'):
    data = [-1, 0, 2, 3]
    density = s.kde(data, 0.75, kernel)
    cdf = s.kde(data, 0.75, kernel, cumulative=True)
    sample = s.kde_random(data, 0.75, kernel, seed=120)
    print(kernel, [round(density(x), 10) for x in (-2, -0.5, 0, 1, 2, 5)])
    print([round(cdf(x), 10) for x in (-2, -0.5, 0, 1, 2, 5)])
    print([round(sample(), 10) for _ in range(4)])
