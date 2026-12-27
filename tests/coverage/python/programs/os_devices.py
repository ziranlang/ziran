# Covers: stdlib.os.major stdlib.os.minor stdlib.os.makedev stdlib.os.device_encoding
import os

for major, minor in ((0, 0), (8, 1), (4095, 255), (4096, 256), (2**31, 2**31 + 1), (-1, -1)):
    dev = os.makedev(major, minor)
    print(dev, os.major(dev), os.minor(dev))
for op in (lambda: os.major(-2), lambda: os.minor(2**64), lambda: os.makedev(0, 2**32)):
    try:
        op()
    except OverflowError as error:
        print(str(error))
with open('regular', 'wb') as f:
    print(os.device_encoding(f.fileno()), os.device_encoding(fd=-1))
