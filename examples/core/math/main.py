import numpy as np

samples = np.array([10, 20, 30, 40, 50, 60])
for value in samples[::-2]:
    print(int(value))
