# Covers: stdlib.os.getloadavg
import os
import posix

# The samples can change between calls, even within one process.
for loads in (os.getloadavg(), posix.getloadavg()):
    print(type(loads) is tuple, len(loads))
    for value in loads:
        print(type(value) is float, value >= 0, (value * 65536).is_integer())
try:
    os.getloadavg(1)
except TypeError as error:
    print(type(error).__name__)
