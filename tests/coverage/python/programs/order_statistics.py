# Covers: stdlib.statistics
# Calls: stdlib.statistics.NormalDist.overlap stdlib.statistics.NormalDist.quantiles stdlib.statistics.NormalDist.samples stdlib.statistics.median_high stdlib.statistics.median_low stdlib.statistics.multimode
import statistics as s

for values in ([4, 2, 9, 3], [2, 1, 3, 2, 3], [5]):
    print(s.median_low(values), s.median_high(values), s.multimode(values))
print(s.multimode([]), s.multimode('baabccdd'))
for median in (s.median_low, s.median_high):
    try:
        median([])
    except s.StatisticsError as error:
        print(str(error))
first = s.NormalDist(3, 2)
second = s.NormalDist(-1, 1)
print(round(first.overlap(second), 10), round(second.overlap(first), 10))
print([round(x, 10) for x in first.quantiles(5)])
print([round(x, 10) for x in first.samples(5, seed=42)])
