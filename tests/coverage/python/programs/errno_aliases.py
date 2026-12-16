# Covers: stdlib.errno
from errno import *
import errno as codes

for number in (EAGAIN, EWOULDBLOCK, EDEADLK, EDEADLOCK, ENOTSUP, EOPNOTSUPP):
    print(number, errorcode[number])
print(EACCES == codes.EACCES, errorcode is codes.errorcode)
original = errorcode[EACCES]
errorcode[EACCES] = 'denied'
print(codes.errorcode[codes.EACCES], EACCES)
errorcode[EACCES] = original
try:
    print(errorcode[-1])
except KeyError as error:
    print(type(error).__name__, error.args)
