# Covers: stdlib.os.access stdlib.os.truncate stdlib.os.ftruncate stdlib.os.fchmod stdlib.os.fsync stdlib.os.fdatasync stdlib.os.posix_fadvise stdlib.os.posix_fallocate stdlib.os.fchdir stdlib.os.copy_file_range stdlib.os.sendfile stdlib.os.open stdlib.os.stat stdlib.os.close
import os

os.mkdir('out')
folder = os.open('out', os.O_RDONLY | os.O_DIRECTORY)
print(os.access('out', os.R_OK | os.X_OK), os.access('unknown', os.F_OK))
fd = os.open('file', os.O_CREAT | os.O_RDWR, 0o600, dir_fd=folder)
print(os.fchmod(fd, 0o640), os.fstat(fd).st_mode & 0o777)
print(os.posix_fallocate(fd, 0, 20), os.fstat(fd).st_size)
print(os.posix_fadvise(fd, 0, 10, os.POSIX_FADV_SEQUENTIAL))
print(os.write(fd, b'abcdefghij'), os.fsync(fd), os.fdatasync(fd))
print(os.ftruncate(fd, 8), os.lseek(fd, 0, os.SEEK_CUR))
print(os.fchdir(folder), os.close(folder))
print(os.truncate('file', 11), os.stat('file').st_size, os.pread(fd, 8, 6))
out = os.open('other', os.O_CREAT | os.O_RDWR, 0o600)
print(os.copy_file_range(fd, out, 3, 2, 1), os.lseek(out, 0, os.SEEK_CUR))
print(os.sendfile(out, fd, 0, 2), os.pread(out, 9, 0))
print(os.close(fd), os.close(out))
with open('file', 'rb') as stream:
    print(os.fsync(stream), os.fdatasync(stream))
for op in (lambda: os.fsync(-1), lambda: os.fdatasync(-2), lambda: os.copy_file_range(-1, -1, -1)):
    try:
        op()
    except ValueError as error:
        print(str(error))
