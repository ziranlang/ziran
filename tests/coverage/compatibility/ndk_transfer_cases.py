"""Check shared and explicit offsets, short transfers and descriptor ranges."""


def declarations():
    for header in ('fcntl', 'unistd', 'sys/sendfile', 'sys/uio', 'linux/fs', 'linux/close_range'):
        yield f'#include <{header}.h>'


OPEN = '''
    int src = open("source", O_CREAT | O_EXCL | O_RDWR, 0600);
    int dst = open("target", O_CREAT | O_EXCL | O_RDWR, 0600);
    if (src < 0 || dst < 0 || write(src, "abcdef", 6) != 6 || write(dst, "12", 2) != 2 ||
        lseek(src, 2, SEEK_SET) != 2 || lseek(dst, 1, SEEK_SET) != 1) return 20;
    char b[16]; memset(b, '!', sizeof b); errno = 0;
'''
CLOSE = '''
    if (close(src) || close(dst) || unlink("source") || unlink("target")) return 21;
'''


def state(source=2, target=1, data='12'):
    return (f'lseek(src, 0, SEEK_CUR) == {source} && lseek(dst, 0, SEEK_CUR) == {target} && '
            f'pread(dst, b, sizeof b, 0) == {len(data)} && !memcmp(b, "{data}!", {len(data)+1})')


def transfers():
    for name in ('sendfile', 'sendfile64', 'copy_file_range'):
        copy = name == 'copy_file_range'
        offset = 'off_t' if name == 'sendfile' else 'off64_t'
        start = OPEN + f'{offset} in = 1, out = 0;\n'
        for source in (False, True):
            for target in ((False, True) if copy else (False,)):
                a = '&in' if source else 'NULL'
                b = '&out' if target else 'NULL'
                for length in (0, 3, 12):
                    read = 1 if source else 2
                    write = 0 if target else 1
                    data = 'abcdef'[read:read + length]
                    n = len(data)
                    expected = '12'[:write] + data + '12'[write+n:]
                    call = (f'{name}(src, {a}, dst, {b}, {length}, 0)' if copy else
                            f'{name}(dst, src, {a}, {length})')
                    post = state(2 if source else read + n, 1 if target else write + n, expected)
                    yield name, f'input {a}, output {b}, count {length}', start + f'''
                        ok = {call} == {n} && in == {1+n if source else 1} &&
                             out == {n if target else 0} && {post};''' + CLOSE
        for label, src, dst, error in [('invalid source', '-1', 'dst', 'EBADF'),
                                       ('invalid target', 'src', '-1', 'EBADF'),
                                       ('appending target', 'src', 'dst', 'EBADF' if copy else 'EINVAL')]:
            setup = 'if (fcntl(dst, F_SETFL, O_APPEND)) return 22;' if label.startswith('append') else ''
            call = (f'{name}({src}, &in, {dst}, &out, 1, 0)' if copy else f'{name}({dst}, {src}, &in, 1)')
            yield name, label, start + setup + f'''
                ok = {call} == -1 && errno == {error} && in == 1 && out == 0 && {state()};''' + CLOSE
        # sendfile resumes reading from the growing inode, while copy_file_range
        # bounds this call by the original EOF.
        call = 'copy_file_range(fd, NULL, dst, NULL, 5, 0)' if copy else f'{name}(dst, fd, NULL, 5)'
        done = 4 if copy else 5
        yield name, 'copy via another handle after unlink and growth', f"""
            int fd = open("src", O_CREAT | O_EXCL | O_RDWR, 0600);
            int dst = open("src", O_RDWR);
            if (fd < 0 || dst < 0 || unlink("src") || write(fd, "abcdef", 6) != 6 ||
                lseek(fd, 2, SEEK_SET) != 2 || lseek(dst, 125, SEEK_SET) != 125) return 25;
            char buf[8]; memset(buf, '!', sizeof buf);
            ok = {call} == {done} && lseek(fd, 0, SEEK_CUR) == {2+done} &&
                 lseek(dst, 0, SEEK_CUR) == {125+done} && pread(fd, buf, sizeof buf, 123) == {2+done} &&
                 !memcmp(buf, "\\0\\0cdef\\0", {2+done}) && buf[{2+done}] == '!' &&
                 pread(dst, buf, 6, 0) == 6 && !memcmp(buf, "abcdef", 6);
            if (close(fd) || close(dst)) return 26;"""
    for label, args in [('unknown flags', 'src, &a, dst, &bpos, 2, 1'),
                        ('overlap', 'src, &a, src, &bpos, 3, 0')]:
        yield 'copy_file_range', label, OPEN + f'''
            off64_t a = 1, bpos = 2;
            ok = copy_file_range({args}) == -1 && errno == EINVAL &&
                 a == 1 && bpos == 2 && {state()};''' + CLOSE


def vectors():
    for suffix in ('2', '64v2'):
        for writing in (False, True):
            name = ('pwritev' if writing else 'preadv') + suffix
            start = OPEN + '''
                char a[3] = "XY", c[4] = "pqr";
                struct iovec v[3] = {{a, 2}, {c, 0}, {c, 3}};
            '''
            fd = 'dst' if writing else 'src'
            for position in (0, -1, 4):
                if writing:
                    n = 5
                    if position == 4:
                        post = ('lseek(dst, 0, SEEK_CUR) == 1 && pread(dst, b, sizeof b, 0) == 9 && '
                                '!memcmp(b, "12\\0\\0XYpqr!", 10)')
                    else:
                        post = state(2, 6, '1XYpqr') if position == -1 else state(2, 1, 'XYpqr')
                else:
                    at = 2 if position == -1 else position
                    data = 'abcdef'[at:at+5]
                    n = len(data)
                    tail = data[2:] + 'pqr'[n-2:]
                    post = (f'!strcmp(a, "{data[:2]}") && !strcmp(c, "{tail}") && '
                            + state(2 + n if position == -1 else 2))
                yield name, f'offset {position}, empty middle vector', start + (
                    f'ok = {name}({fd}, v, 3, {position}, 0) == {n} && {post};') + CLOSE
            if writing:
                for position in (0, -1):
                    yield name, f'append for one call at {position}', start + f'''
                        ok = {name}(dst, v, 3, {position}, RWF_APPEND) == 5 &&
                             !(fcntl(dst, F_GETFL) & O_APPEND) &&
                             {state(2, 7 if position == -1 else 1, '12XYpqr')};''' + CLOSE
            for label, descriptor, pos, flags, error in [('bad offset', fd, -2, 0, 'EINVAL'),
                                                        ('bad descriptor', -1, 0, 0, 'EBADF'),
                                                        ('bad flags', fd, 0, '0x40000000', 'EOPNOTSUPP')]:
                yield name, label, start + f'''
                    ok = {name}({descriptor}, v, 3, {pos}, {flags}) == -1 && errno == {error} &&
                         !strcmp(a, "XY") && !strcmp(c, "pqr") && {state()};''' + CLOSE


def checks():
    yield from transfers()
    yield from vectors()
    for name, args in [('readahead', '1, 12'), ('sync_file_range', '1, 0, SYNC_FILE_RANGE_WRITE')]:
        yield name, 'through EOF preserves both offsets', OPEN + (
            f'ok = !{name}(src, {args}) && {state()};') + CLOSE
        yield name, 'invalid descriptor', f'errno = 0; ok = {name}(-1, {args}) == -1 && errno == EBADF;'
    yield 'sync_file_range', 'invalid flags', OPEN + (
        f'ok = sync_file_range(src, 0, 1, 8) == -1 && errno == EINVAL && {state()};') + CLOSE
    yield 'sync_file_range', 'wait for range', OPEN + f'''
        ok = !sync_file_range(src, 1, 3, SYNC_FILE_RANGE_WAIT_BEFORE | SYNC_FILE_RANGE_WRITE |
                              SYNC_FILE_RANGE_WAIT_AFTER) && {state()};''' + CLOSE
    yield 'close_range', 'inclusive range with a gap and two live neighbors', OPEN + '''
        int left = dup(src), a = dup(src), hole = dup(src), c = dup(src), right = dup(src);
        if (left < 0 || a != left+1 || hole != a+1 || c != hole+1 || right != c+1 || close(hole)) return 23;
        ok = !close_range(a, c, CLOSE_RANGE_CLOEXEC) && !fcntl(left, F_GETFD) && !fcntl(right, F_GETFD) &&
             fcntl(a, F_GETFD) == FD_CLOEXEC && fcntl(c, F_GETFD) == FD_CLOEXEC && !close_range(a, c, 0) &&
             fcntl(a, F_GETFD) == -1 && errno == EBADF && fcntl(c, F_GETFD) == -1 && errno == EBADF &&
             read(left, b, 1) == 1 && read(right, b+1, 1) == 1 && !memcmp(b, "cd", 2);
        if (close(left) || close(right)) return 24;''' + CLOSE
    for label, args in [('reversed bounds', 'dst, src, 0'), ('invalid flags', 'src, src, 1')]:
        yield 'close_range', label, OPEN + f'ok = close_range({args}) == -1 && errno == EINVAL && {state()};' + CLOSE
