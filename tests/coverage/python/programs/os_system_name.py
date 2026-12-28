# Covers: stdlib.os.uname
import os
import posix

row = os.uname()
print(type(row) is os.uname_result, type(row) is posix.uname_result, len(row))
print(row == posix.uname(), row is os.uname(), row.sysname, row.machine)
print(tuple(row) == (row.sysname, row.nodename, row.release, row.version, row.machine))
print(all(type(value) is str and len(value) > 0 and '\0' not in value for value in row))
for query in (os.uname, posix.uname):
    for args, kwargs in [((1,), {}), ((), {'extra': 'name'})]:
        try:
            query(*args, **kwargs)
        except TypeError as exc:
            print(str(exc))
