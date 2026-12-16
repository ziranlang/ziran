import numpy as np

for i in range(16):
    print(int(round(np.linalg.det([[i, 2, 1], [3, 8, i], [4, 0, 7]]))))
