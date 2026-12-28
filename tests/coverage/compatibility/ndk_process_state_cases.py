"""Only inspect the probe's own executable, name and self-created variables."""

import ndk_environ_cases
import ndk_prctl_cases


def declarations():
    yield from ndk_prctl_cases.declarations()
    yield '#include <sys/auxv.h>'
    yield '#include <sys/stat.h>'
    yield from ndk_environ_cases.declarations()


def checks():
    for key, reader in [('AT_PAGESZ', 'getpagesize()'), ('AT_CLKTCK', 'sysconf(_SC_CLK_TCK)'),
                        ('AT_UID', 'getuid()'), ('AT_EUID', 'geteuid()'),
                        ('AT_GID', 'getgid()'), ('AT_EGID', 'getegid()')]:
        yield 'getauxval', key + ' agrees with ' + reader, f'''
            unsigned long expected = {reader};
            errno = 0;
            ok = getauxval({key}) == expected && errno == 0;'''
    yield 'getauxval', 'executable path identifies the running binary', '''
        struct stat path, self;
        const char *file = (const char *)getauxval(AT_EXECFN);
        ok = file && *file && !stat(file, &path) && !stat("/proc/self/exe", &self) &&
             S_ISREG(path.st_mode) && path.st_dev == self.st_dev && path.st_ino == self.st_ino;'''
    yield 'getauxval', 'unknown entry differs from a zero value', '''
        errno = 0;
        ok = getauxval(~0UL) == 0 && errno == ENOENT;
        errno = 0;
        ok = ok && getauxval(AT_SECURE) == 0 && errno == 0;'''
    yield from ndk_prctl_cases.checks()
    yield from ndk_environ_cases.checks()
