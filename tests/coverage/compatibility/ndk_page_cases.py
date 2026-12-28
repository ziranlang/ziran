"""Only touch short-lived private anonymous mappings in the probe process."""


def declarations():
    yield '#include <sys/mman.h>'
    yield '#include <unistd.h>'
    yield '''
    #define RW (PROT_READ | PROT_WRITE)
    static unsigned char *pages(size_t length) {
        unsigned char *p = mmap(NULL, length, RW, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (p == MAP_FAILED) abort();
        return p;
    }
    /* mincore specifies only the low bit of each returned byte. */
    static int resident(unsigned char *p, size_t n, int mask) {
        unsigned char v[5] = {91, 92, 93, 94, 95};
        size_t count = (n + getpagesize() - 1) / getpagesize();
        if (count > 3) abort();
        /* A skipped output byte must fail even when the expected bit is 0. */
        for (size_t i = 0; i < count; ++i) v[i + 1] = 1 ^ ((mask >> i) & 1);
        if (mincore(p, n, v + 1) || v[0] != 91) return 0;
        for (size_t i = 0; i < count; ++i)
            if ((v[i + 1] & 1) != ((mask >> i) & 1)) return 0;
        for (size_t i = count + 1; i < sizeof v; ++i)
            if (v[i] != 91 + i) return 0;
        return 1;
    }
    /* Ask the kernel to copy one byte. Never dereference a forbidden page. */
    static int transfer(unsigned char *at, int into_page, int allowed, unsigned char value) {
        int fd[2];
        if (pipe(fd)) abort();
        if (into_page && write(fd[1], &value, 1) != 1) abort();
        errno = 0;
        ssize_t n = into_page ? read(fd[0], at, 1) : write(fd[1], at, 1);
        int good = allowed ? n == 1 : n == -1 && errno == EFAULT;
        if (!into_page && n == 1) {
            unsigned char got;
            if (read(fd[0], &got, 1) != 1 || got != value) good = 0;
        }
        if (close(fd[0]) || close(fd[1])) abort();
        return good;
    }
    static int pinned(unsigned char *p, size_t n) {
        errno = 0;
        return madvise(p, n, MADV_DONTNEED) == -1 && errno == EINVAL;
    }
    static int discard(unsigned char *p, size_t n) {
        return !madvise(p, n, MADV_DONTNEED) && resident(p, n, 0);
    }'''


START = '''
    size_t page = getpagesize();
    unsigned char *p = pages(3 * page);'''
END = '''
    if (munmap(p, 3 * page)) abort();'''


def checks():
    yield 'mincore', 'untouched pages, sparse writes and discard', START + '''
        ok = resident(p, 3 * page, 0);
        p[0] = 41;
        p[3 * page - 1] = 53;
        ok = ok && resident(p, 3 * page, 5) && discard(p, page) && resident(p, 3 * page, 4);
    ''' + END
    yield 'mincore', 'round a partial page and preserve adjacent output', START + '''
        p[page] = 1;
        ok = resident(p, 0, 0) && resident(p, page, 0) && resident(p, page + 1, 2);
    ''' + END
    for prot, readable in [('PROT_READ', 1), ('PROT_NONE', 0)]:
        yield 'mprotect', f'{prot} on one byte, both boundaries and restoration', START + f'''
            p[page] = 17;
            p[2 * page - 1] = 19;
            ok = !mprotect(p + page, 1, {prot}) &&
                 transfer(p + page, 0, {readable}, 17) && transfer(p + page, 1, 0, 33) &&
                 transfer(p + 2 * page - 1, 0, {readable}, 19) &&
                 transfer(p + 2 * page - 1, 1, 0, 35) &&
                 transfer(p + page - 1, 1, 1, 23) && transfer(p + 2 * page, 1, 1, 29);
            if (mprotect(p + page, page, RW)) abort();
            ok = ok && p[page] == 17 && p[2 * page - 1] == 19 &&
                 p[page - 1] == 23 && p[2 * page] == 29 &&
                 transfer(p + page, 1, 1, 37) && p[page] == 37;
        ''' + END
    for name, args in [('mincore', 'v'), ('mprotect', 'PROT_NONE')]:
        yield name, 'unaligned start', START + f'''
            unsigned char v[1] = {{55}};
            errno = 0;
            ok = {name}(p + 1, 1, {args}) == -1 && errno == EINVAL && v[0] == 55;
        ''' + END
    for name, suffix in [('mlock', ''), ('mlock2', ', 0')]:
        yield name, 'immediate lock across a boundary', START + f'''
            ok = !{name}(p + page - 1, 2{suffix}) && resident(p, 3 * page, 3) &&
                 pinned(p, page) && pinned(p + page, page) && discard(p + 2 * page, page);
        ''' + END
    yield 'mlock2', 'on-fault locking leaves untouched pages absent', START + '''
        ok = !mlock2(p, 2 * page, MLOCK_ONFAULT) && resident(p, 3 * page, 0);
        p[page] = 29;
        ok = ok && resident(p, 3 * page, 2) && pinned(p + page, page) && p[page] == 29;
    ''' + END
    yield 'mlock2', 'on-fault lock covers existing and newly touched pages', START + '''
        p[0] = 31;
        ok = !mlock2(p, 2 * page, MLOCK_ONFAULT) && resident(p, 3 * page, 1) &&
             pinned(p, page) && p[0] == 31;
        p[page] = 47;
        ok = ok && pinned(p + page, page) && resident(p, 3 * page, 3) &&
             !munlock(p, 2 * page) && discard(p, 2 * page);
    ''' + END
    yield 'munlock', 'repeated unlock preserves data and permits later discard', START + '''
        p[0] = 61;
        ok = !mlock(p, page) && !munlock(p, page) && !munlock(p, page) &&
             p[0] == 61 && discard(p, page) && p[0] == 0;
    ''' + END
    yield 'mlock2', 'unknown flags leave the mapping unlocked', START + '''
        errno = 0;
        ok = mlock2(p, page, 0x40000000) == -1 && errno == EINVAL && discard(p, page);
    ''' + END
    yield 'munlock', 'unlock only the middle page after overlapping locks', START + '''
        if (mlock(p, 3 * page) || mlock(p + page, page)) abort();
        p[page] = 99;
        ok = !munlock(p + page + 1, 1) && discard(p + page, page) &&
             pinned(p, page) && pinned(p + 2 * page, page) && p[page] == 0;
    ''' + END
    for name, args in [('mincore', ', v'), ('mprotect', ', PROT_READ'), ('mlock', ''),
                       ('mlock2', ', MLOCK_ONFAULT'), ('munlock', '')]:
        yield name, 'unmapped interior page', START + f'''
            unsigned char v[1] = {{69}};
            if (munmap(p + page, page)) abort();
            errno = 0;
            ok = {name}(p + page, page{args}) == -1 && errno == ENOMEM && v[0] == 69;
        ''' + END
    yield 'mlockall', 'lock future mappings only', START + '''
        if (mlockall(MCL_FUTURE)) abort();
        unsigned char *later = pages(page);
        ok = discard(p, page) && pinned(later, page);
        if (munlockall() || munmap(later, page)) abort();
    ''' + END
    for flags in ('0', 'MCL_ONFAULT', '0x40000000'):
        yield 'mlockall', f'invalid flags {flags}', f'''
            errno = 0;
            ok = mlockall({flags}) == -1 && errno == EINVAL;
            if (munlockall()) abort();'''
    yield 'munlockall', 'release existing locks and cancel future locks', START + '''
        if (mlock(p, page) || mlockall(MCL_FUTURE)) abort();
        unsigned char *during = pages(page);
        ok = pinned(p, page) && pinned(during, page);
        if (munlockall()) abort();
        unsigned char *after = pages(page);
        ok = ok && discard(p, page) && discard(during, page) && discard(after, page);
        if (munmap(during, page) || munmap(after, page)) abort();
    ''' + END
