import statistics

for i in range(16):
    print(round(statistics.covariance([1, 2, 4, i], [8, 6, i, 2]) * 12))
