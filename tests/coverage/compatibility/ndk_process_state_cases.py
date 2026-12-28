"""Only inspect the probe's own executable, name and self-created variables."""

import ndk_prctl_cases


def declarations():
    yield from ndk_prctl_cases.declarations()
    yield '#include <sys/auxv.h>'
    yield '#include <sys/stat.h>'
    yield '#include <unistd.h>'
    yield '''
    static int single_entry(const char *assignment) {
        return environ && environ[0] && !environ[1] && !strcmp(environ[0], assignment);
    }'''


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
    yield 'environ', 'clear and repopulate a terminated vector', '''
        ok = !clearenv() && (!environ || !environ[0]) && !setenv("ZXA", "", 1) && single_entry("ZXA=");'''
    yield 'environ', 'replace owned storage without duplicating a key', '''
        char value[] = "red";
        if (clearenv() || setenv("ZXA", value, 1)) abort();
        value[0] = 'b';
        ok = single_entry("ZXA=red") && !setenv("ZXA", "one=two", 1) && single_entry("ZXA=one=two") &&
             getenv("ZXA") == environ[0] + 4;'''
    yield 'environ', 'borrow caller storage and observe both edits', '''
        static char entry[] = "ZXA=cat";
        if (clearenv() || putenv(entry)) abort();
        ok = single_entry("ZXA=cat") && environ[0] == entry;
        entry[2] = 'B';
        entry[4] = 'b';
        ok = ok && single_entry("ZXB=bat") && !getenv("ZXA") && getenv("ZXB") == entry + 4;'''
    yield 'environ', 'remove only the shorter name and retain terminator', '''
        if (clearenv() || setenv("ZXA", "1", 1) || setenv("ZXAB", "2", 1)) abort();
        ok = environ && environ[0] && environ[1] && !environ[2] &&
             !unsetenv("ZXA") && single_entry("ZXAB=2") && !unsetenv("ZXAB") &&
             (!environ || !environ[0]);'''
