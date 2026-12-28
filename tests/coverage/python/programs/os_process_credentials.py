# Covers: stdlib.os.getuid stdlib.os.geteuid stdlib.os.getresuid stdlib.os.getgid stdlib.os.getegid stdlib.os.getresgid stdlib.os.getgroups
import os
import posix

users = os.getresuid()
groups = os.getresgid()
for ids in (users, groups):
    print(type(ids) is tuple, len(ids), all(type(i) is int and 0 <= i < 2**32 for i in ids))
print(users[:2] == (os.getuid(), os.geteuid()), users == posix.getresuid())
print(groups[:2] == (os.getgid(), os.getegid()), groups == posix.getresgid())
extra = os.getgroups()
print(type(extra) is list, all(type(i) is int and 0 <= i < 2**32 for i in extra))
print(extra == sorted(extra), extra == posix.getgroups())
extra.append(-1)
print(-1 not in os.getgroups())
for query in (os.getuid, os.geteuid, os.getresuid, os.getgid, os.getegid, os.getresgid, os.getgroups):
    try:
        query(1)
    except TypeError as error:
        print(type(error).__name__)
