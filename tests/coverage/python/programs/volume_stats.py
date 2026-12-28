# Covers: stdlib.os.statvfs stdlib.os.fstatvfs stdlib.os.statvfs_result
import os
from pathlib import Path
import posix

p = Path('volume')
p.write_bytes(b'hello')
fd = os.open(p, os.O_RDONLY)
try:
    rows = [os.statvfs(path=p), os.statvfs(fd), os.fstatvfs(fd), posix.statvfs(b'volume'), posix.fstatvfs(fd)]
    for st in rows:
        print(type(st) is os.statvfs_result, len(st), st.n_fields, st.n_sequence_fields)
        print(tuple(st) == (st.f_bsize, st.f_frsize, st.f_blocks, st.f_bfree, st.f_bavail,
                            st.f_files, st.f_ffree, st.f_favail, st.f_flag, st.f_namemax))
        print(st.f_bsize > 0, st.f_frsize > 0, st.f_blocks > 0, 0 <= st.f_bavail <= st.f_bfree <= st.f_blocks,
              0 <= st.f_favail <= st.f_ffree <= st.f_files, st.f_namemax > 0)
        print(st.f_fsid == rows[0].f_fsid, st.f_blocks == rows[0].f_blocks, st.f_flag == rows[0].f_flag)
finally:
    os.close(fd)
for func, arg in [(os.fstatvfs, fd), (os.statvfs, fd), (os.statvfs, 'missing'), (os.statvfs, p / 'leaf')]:
    try:
        func(arg)
    except OSError as exc:
        print(type(exc).__name__, exc.errno, exc.filename == fd if arg == fd else exc.filename)

for func in (os.statvfs, os.fstatvfs):
    for bad in (None, 1.25, -1, -2, -2147483649, 2147483648, b'bad\x00'):
        try:
            func(bad)
        except (OSError, TypeError, ValueError, OverflowError) as exc:
            print(type(exc).__name__, str(exc))
