"""File range allocation, advice and synchronization against Bionic."""


def declarations():
    yield '#include <fcntl.h>'
    yield '#include <unistd.h>'
    yield '#include <sys/stat.h>'


START = '''
    int fd = open("range", O_CREAT | O_EXCL | O_RDWR, 0600);
    if (fd < 0 || write(fd, "abcde", 5) != 5 || lseek(fd, 2, SEEK_SET) != 2) return 2;
    char b[16]; memset(b, 88, sizeof b); errno = 0;
'''
FINISH = '''
    if (close(fd) || unlink("range")) return 3;
'''


def unchanged():
    return ('lseek(fd, 0, SEEK_CUR) == 2 && pread(fd, b, sizeof b, 0) == 5 && '
            '!memcmp(b, "abcdeX", 6)')


def checks():
    for suffix in ('', '64'):
        advice = 'posix_fadvise' + suffix
        for kind in ('NORMAL', 'RANDOM', 'SEQUENTIAL', 'WILLNEED', 'DONTNEED', 'NOREUSE'):
            yield advice, kind + ' through EOF', START + (
                f'ok = !{advice}(fd, 1, 0, POSIX_FADV_{kind}) && {unchanged()};') + FINISH
        for label, args, error in [('unknown advice', 'fd, 0, 1, 99', 'EINVAL'),
                                   ('negative offset', 'fd, -1, 1, POSIX_FADV_NORMAL', 'EINVAL'),
                                   ('negative length', 'fd, 1, -1, POSIX_FADV_NORMAL', 'EINVAL'),
                                   ('bad descriptor', '-1, 1, 1, POSIX_FADV_NORMAL', 'EBADF')]:
            yield advice, label, START + f'errno = EDOM; ok = {advice}({args}) == {error} && errno == EDOM && {unchanged()};' + FINISH
        for posix in (False, True):
            name = ('posix_' if posix else '') + 'fallocate' + suffix
            mode = '' if posix else '0, '
            yield name, 'extend through gap without moving offset', START + f'''
                ok = !{name}(fd, {mode}7, 4) && lseek(fd, 0, SEEK_CUR) == 2 &&
                     pread(fd, b, sizeof b, 0) == 11 && !memcmp(b, "abcde\\0\\0\\0\\0\\0\\0X", 12);''' + FINISH
            yield name, 'preserve existing bytes', START + f'ok = !{name}(fd, {mode}2, 2) && {unchanged()};' + FINISH
            for label, fd, args, error in [('negative offset', 'fd', '-1, 2', 'EINVAL'),
                                           ('zero length', 'fd', '1, 0', 'EINVAL'),
                                           ('negative length', 'fd', '1, -2', 'EINVAL'),
                                           ('closed descriptor', '-1', '0, 1', 'EBADF'),
                                           ('read only', 'rd', '0, 1', 'EBADF')]:
                test = error + ' && errno == EDOM' if posix else '-1 && errno == ' + error
                yield name, label, START + f'''
                    int rd = open("range", O_RDONLY); if (rd < 0) return 4;
                    errno = EDOM; ok = {name}({fd}, {mode}{args}) == {test} && {unchanged()};
                    if (close(rd)) return 5;''' + FINISH
            if posix:
                continue
            yield name, 'reserve capacity beyond EOF', START + (
                f'ok = !{name}(fd, FALLOC_FL_KEEP_SIZE, 5, 128) && {unchanged()};') + FINISH
            yield name, 'punch two bytes without shrinking', START + f'''
                ok = !{name}(fd, FALLOC_FL_PUNCH_HOLE | FALLOC_FL_KEEP_SIZE, 1, 2) &&
                     lseek(fd, 0, SEEK_CUR) == 2 && pread(fd, b, sizeof b, 0) == 5 &&
                     !memcmp(b, "a\\0\\0deX", 6);''' + FINISH
            yield name, 'zero existing bytes through EOF and extend', START + f"""
                ok = !{name}(fd, FALLOC_FL_ZERO_RANGE, 3, 5) &&
                     lseek(fd, 0, SEEK_CUR) == 2 && pread(fd, b, sizeof b, 0) == 8 &&
                     !memcmp(b, "abc\\0\\0\\0\\0\\0X", 9);""" + FINISH
            yield name, 'zero past EOF and preserve size', START + f"""
                ok = !{name}(fd, FALLOC_FL_ZERO_RANGE | FALLOC_FL_KEEP_SIZE, 3, 5) &&
                     lseek(fd, 0, SEEK_CUR) == 2 && pread(fd, b, sizeof b, 0) == 5 &&
                     !memcmp(b, "abc\\0\\0X", 6);""" + FINISH
            for flag, error in [('FALLOC_FL_PUNCH_HOLE', 'EOPNOTSUPP'), ('0x40000000', 'EOPNOTSUPP')]:
                yield name, 'invalid flags ' + flag, START + (
                    f'ok = {name}(fd, {flag}, 0, 1) == -1 && errno == {error} && {unchanged()};') + FINISH
    for name in ('fsync', 'fdatasync'):
        yield name, 'shared offset and independent readback', START + f'''
            int other = open("range", O_RDONLY);
            if (other < 0) return 6;
            ok = !{name}(fd) && read(other, b, sizeof b) == 5 && !memcmp(b, "abcdeX", 6) && {unchanged()};
            if (close(other)) return 7;''' + FINISH
        yield name, 'invalid descriptor', f'errno = 0; ok = {name}(-1) == -1 && errno == EBADF;'
    yield 'isatty', 'regular file', START + f'ok = !isatty(fd) && errno == ENOTTY && {unchanged()};' + FINISH
    yield 'isatty', 'invalid descriptor', 'errno = 0; ok = !isatty(-1) && errno == EBADF;'
