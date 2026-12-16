import random

for i in range(16):
    random.seed('café' + str(i))
    print(random.getrandbits(32))
