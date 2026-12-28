"""Only inspect the probe's own executable, name and self-created variables."""


def declarations():
    yield '#include <pthread.h>'
    yield '#include <sys/auxv.h>'
    yield '#include <sys/prctl.h>'
    yield '#include <sys/stat.h>'
    yield '#include <unistd.h>'
    yield '''
    static int name_matches(const char *expected) {
        char observed[17], other[17];
        memset(observed, 1, sizeof observed);
        memset(other, 1, sizeof other);
        return !prctl(PR_GET_NAME, observed, 0L, 0L, 0L) &&
               !pthread_getname_np(pthread_self(), other, 16) &&
               observed[16] == 1 && other[16] == 1 &&
               !strncmp(observed, expected, 16) && !strncmp(other, expected, 16);
    }
    static int renamed(const char *name, const char *expected) {
        char saved[16];
        if (pthread_getname_np(pthread_self(), saved, sizeof saved)) abort();
        int ok = !prctl(PR_SET_NAME, name, 0L, 0L, 0L) && name_matches(expected);
        if (pthread_setname_np(pthread_self(), saved) || !name_matches(saved)) abort();
        return ok;
    }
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
    for name in ('ndk-probe', '123456789abcdef', '123456789abcdef-overflow', ''):
        yield 'prctl', f'set and restore {len(name)} byte thread name', f'ok = renamed("{name}", "{name[:15]}");'
    yield 'prctl', 'invalid operation preserves thread name', '''
        char saved[16];
        if (pthread_getname_np(pthread_self(), saved, sizeof saved)) abort();
        errno = 0;
        ok = prctl(-1, 0L, 0L, 0L, 0L) == -1 && errno == EINVAL && name_matches(saved);'''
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
