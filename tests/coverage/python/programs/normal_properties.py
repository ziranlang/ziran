# Covers: stdlib.statistics.NormalDist
# Reads: stdlib.statistics.NormalDist.mean stdlib.statistics.NormalDist.median stdlib.statistics.NormalDist.mode stdlib.statistics.NormalDist.stdev stdlib.statistics.NormalDist.variance
from statistics import NormalDist

for dist in (NormalDist(), NormalDist(2, 0), NormalDist(-3.5, 1.25)):
    print(dist.mean, dist.median, dist.mode, dist.stdev, dist.variance)
