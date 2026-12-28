"""Compare scalar auxiliary vector entries with independent process queries."""


def declarations():
    yield '#include <unistd.h>'
    yield '#include <sys/auxv.h>'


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
