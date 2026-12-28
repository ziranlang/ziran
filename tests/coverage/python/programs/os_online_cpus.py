# Covers: stdlib.os.cpu_count
import errno
import os
import posix

# An online CPU count belongs to the executing machine. Check it against
# the live system query on each target, including an unavailable provider.
count = os.cpu_count()
try:
    online = os.sysconf('SC_NPROCESSORS_ONLN')
except OSError as error:
    assert error.errno == errno.ENOSYS
    assert count is None
else:
    assert type(count) is int and count > 0 and count == online
print(count == posix.cpu_count())
for call in (lambda: os.cpu_count(1), lambda: posix.cpu_count(key=1)):
    try:
        call()
    except TypeError as error:
        print(type(error).__name__)
