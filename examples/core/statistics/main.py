import statistics

samples = [1, 2, 3]
samples = samples[1:] + [9]
print(samples[0])
print(round(statistics.mean(samples) * 100))
