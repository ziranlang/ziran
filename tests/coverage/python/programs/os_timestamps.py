# Covers: stdlib.os.utime stdlib.os.stat stdlib.os.lstat stdlib.os.fstat stdlib.os.open stdlib.os.close
import os

os.mkdir('dir')
folder = os.open('dir', os.O_RDONLY | os.O_DIRECTORY)
fd = os.open('file', os.O_CREAT | os.O_RDWR, dir_fd=folder)
os.symlink('file', 'dir/link')
for pair in ((0, 1), (-1, -1234567890), (1711111111123456789, 1777777777987654321)):
    print(os.utime(fd, ns=pair))
    st = os.stat('link', dir_fd=folder)
    print(st.st_atime_ns, st.st_mtime_ns, os.fstat(fd).st_ino == st.st_ino)
print(os.utime(fd, (-0.9, -1.1)), os.fstat(fd).st_atime_ns, os.fstat(fd).st_mtime_ns)
os.rename('dir', 'renamed')
print(os.utime('link', (-4.25, 23.5), dir_fd=folder, follow_symlinks=False))
print(os.lstat('link', dir_fd=folder).st_mtime_ns, os.stat('link', dir_fd=folder, follow_symlinks=False).st_atime_ns)
print(os.stat(b'file', dir_fd=folder).st_mtime_ns)
print(os.utime('renamed/file'), os.fstat(fd).st_mtime_ns > 0)
for op in (lambda: os.utime(fd, ns=None), lambda: os.utime(fd, (1, 2), ns=(1, 2)),
           lambda: os.utime(fd, follow_symlinks=False), lambda: os.stat(fd, dir_fd=folder)):
    try:
        op()
    except (TypeError, ValueError) as error:
        print(type(error).__name__, str(error))
print(os.close(fd), os.close(folder))
