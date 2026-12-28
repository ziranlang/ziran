"""i686 Bionic's raw 64-bit file advice call and errno convention."""

import ndk_storage_cases as storage


def declarations():
    yield from storage.declarations()
    yield '''#ifdef __ANDROID__
    int __fadvise64(int, off64_t, off64_t, int);
    #endif'''


def checks():
    name = '__fadvise64'
    for kind in ('NORMAL', 'RANDOM', 'SEQUENTIAL', 'WILLNEED', 'DONTNEED', 'NOREUSE'):
        yield name, kind + ' through EOF', storage.START + f'''
            errno = EDOM;
            ok = !__fadvise64(fd, 1, 0, POSIX_FADV_{kind}) && errno == EDOM && {storage.unchanged()};''' + storage.FINISH
    for label, args, error in (
        ('bounded region', 'fd, 1, 3, POSIX_FADV_RANDOM', None),
        ('wide offset', 'fd, 4294967299LL, 2, POSIX_FADV_NORMAL', None),
        ('wide length', 'fd, 1, 4294967299LL, POSIX_FADV_NORMAL', None),
        ('negative offset', 'fd, -1, 2, POSIX_FADV_NORMAL', 'EINVAL'),
        ('negative length', 'fd, 1, -1, POSIX_FADV_NORMAL', 'EINVAL'),
        ('negative high offset word', 'fd, -4294967296LL, 1, POSIX_FADV_NORMAL', 'EINVAL'),
        ('negative high length word', 'fd, 1, -4294967296LL, POSIX_FADV_NORMAL', 'EINVAL'),
        ('negative advice', 'fd, 0, 0, -1', 'EINVAL'),
        ('unknown advice', 'fd, 0, 0, 6', 'EINVAL'),
        ('bad descriptor', '-1, 0, 1, POSIX_FADV_NORMAL', 'EBADF'),
        ('descriptor before advice', '-1, 0, 1, 6', 'EBADF'),
    ):
        result = '-1 && errno == ' + error if error else '0 && errno == EDOM'
        yield name, label, storage.START + f'''
            errno = EDOM;
            ok = __fadvise64({args}) == {result} && {storage.unchanged()};''' + storage.FINISH
    yield name, 'closed descriptor', storage.START + f'''
        int other = dup(fd); if (other < 0 || close(other)) return 4;
        errno = EDOM;
        ok = __fadvise64(other, 0, 1, POSIX_FADV_NORMAL) == -1 && errno == EBADF && {storage.unchanged()};''' + storage.FINISH
    for end in (0, 1):
        yield name, f'pipe end {end}', f'''
            int p[2]; char b[2] = {{0, 88}};
            if (pipe(p) || write(p[1], "A", 1) != 1) return 5;
            errno = EDOM;
            ok = __fadvise64(p[{end}], 0, 0, POSIX_FADV_NORMAL) == -1 && errno == ESPIPE &&
                 read(p[0], b, 1) == 1 && b[0] == 'A' && b[1] == 88;
            if (close(p[0]) || close(p[1])) return 6;'''
