# Covers: stdlib.pickle stdlib.pickletools
# Calls: stdlib.pickletools.genops
from pickle import dumps, loads
from pickletools import genops

for size in [0, 1, 255, 256, 999, 1000, 1001, 2000, 2001]:
    value = list(range(size))
    packet = dumps(value)
    print(size, len(packet), loads(packet) == value, [(op.name, pos) for op, arg, pos in genops(packet) if op.name in ('APPEND', 'APPENDS', 'MARK', 'STOP')])
for bits in [1, 30, 31, 32, 54, 65, 256, 2040, 2048]:
    for value in [2**bits, -(2**bits), -(2**bits)-1]:
        packet = dumps(value)
        print(bits, len(packet), loads(packet) == value, list(packet[-6:]))
