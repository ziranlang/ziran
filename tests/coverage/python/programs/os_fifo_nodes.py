# Covers: stdlib.os.mkfifo stdlib.os.mknod stdlib.os.fstat stdlib.os.stat stdlib.os.open stdlib.os.read stdlib.os.write stdlib.os.umask stdlib.stat
import os
import stat


class Channel:
    def __fspath__(self):
        return b'queue-\xff'


prior = os.umask(0o027)
os.mkdir('work')
root = os.open('work', os.O_RDONLY | os.O_DIRECTORY)
try:
    print(os.mkfifo(Channel(), dir_fd=root))
    print(os.mknod('fifo', mode=stat.S_IFIFO | 0o677, device=0, dir_fd=root))
    print(os.mknod('file', dir_fd=root))
    for name in (Channel(), 'fifo', 'file'):
        info = os.stat(name, dir_fd=root)
        print(stat.S_ISFIFO(info.st_mode), stat.S_ISREG(info.st_mode), oct(stat.S_IMODE(info.st_mode)))
        r = os.open(name, os.O_RDONLY | os.O_NONBLOCK, dir_fd=root)
        w = os.open(name, os.O_WRONLY | os.O_NONBLOCK, dir_fd=root)
        try:
            print(os.fstat(r).st_ino == info.st_ino == os.fstat(w).st_ino,
                  os.fstat(r).st_mode == info.st_mode, os.write(w, b'pipe'), os.read(r, 4))
        finally:
            os.close(r)
            os.close(w)
    for make in (os.mkfifo, os.mknod):
        try:
            make('work/file')
        except OSError as error:
            print(str(error), error.filename)
        for name in (b'fifo', 'file', 'missing/sub'):
            try:
                make(name, dir_fd=root)
            except OSError as error:
                print(type(error).__name__, error.errno, error.filename)
finally:
    os.close(root)
    os.umask(prior)
