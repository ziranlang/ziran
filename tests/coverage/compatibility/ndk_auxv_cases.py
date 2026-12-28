"""Check auxiliary vector entries against independent process queries."""


def declarations():
    yield '#include <unistd.h>'
    yield '#include <sys/auxv.h>'
    yield '#include <sys/stat.h>'


def checks():
    for key, query in [('AT_PAGESZ', 'getpagesize()'), ('AT_CLKTCK', 'sysconf(_SC_CLK_TCK)'),
                       ('AT_UID', 'getuid()'), ('AT_EUID', 'geteuid()'),
                       ('AT_GID', 'getgid()'), ('AT_EGID', 'getegid()')]:
        yield 'getauxval', f'{key} agrees with {query} and preserves errno', f'''
            unsigned long expected=(unsigned long){query};
            errno=EDOM;
            unsigned long value=getauxval({key});
            ok=value==expected && errno==EDOM;
            errno=0;
            ok=ok && getauxval({key})==value && !errno;'''
    for key in ('AT_NULL', '0x7ffffffful', '~0ul'):
        yield 'getauxval', f'absent key {key} followed by valid page size', f'''
            unsigned long page=(unsigned long)sysconf(_SC_PAGESIZE);
            errno=EDOM;
            ok=getauxval({key})==0 && errno==ENOENT && getauxval(AT_PAGESZ)==page && errno==ENOENT;'''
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
