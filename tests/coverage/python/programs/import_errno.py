# Covers: stdlib.errno
import errno
from errno import errorcode as names, ENOENT

print(errno.__name__, hasattr(errno, '__all__'), names is errno.errorcode)
print(ENOENT, names[ENOENT], len(names), names.get(0))
for number, name in names.items():
    print(number, name, getattr(errno, name))
