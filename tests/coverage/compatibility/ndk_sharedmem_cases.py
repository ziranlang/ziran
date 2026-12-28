"""Check Android shared memory with live mappings and duplicate descriptors."""


def declarations():
    yield '#include <android/sharedmem.h>'
    yield '#include <sys/mman.h>'
    yield '#include <unistd.h>'
    yield '#include <fcntl.h>'
    yield '''
static int blocked(int fd, int prot) {
    errno = 0;
    void *p = mmap(NULL, 128, prot, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) return errno != 0;
    if (munmap(p, 128)) abort();
    return 0;
}'''


def checks():
    yield 'ASharedMemory_create', 'zero length', 'ok = ASharedMemory_create("empty", 0) == -EINVAL;'
    for name, size in [('NULL', 1), ('""', 239), ('"unrounded"', 4097)]:
        yield 'ASharedMemory_create', f'zero fill and lifetime after close {size}', f'''
            int fd = ASharedMemory_create({name}, {size});
            if (fd < 0) return 41;
            unsigned char *p = mmap(NULL, {size}, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
            if (p == MAP_FAILED || close(fd)) return 42;
            ok = 1;
            for (int i = 0; i < {size}; i++) if (p[i]) ok = 0;
            p[{size}-1] = 171;
            ok = ok && p[{size}-1] == 171;
            if (munmap(p, {size})) return 43;'''
    yield 'ASharedMemory_create', 'equal names create independent storage', '''
        int a = ASharedMemory_create("same", 128), b = ASharedMemory_create("same", 128);
        if (a < 0 || b < 0 || a == b) return 44;
        unsigned char *p = mmap(NULL, 128, PROT_READ | PROT_WRITE, MAP_SHARED, a, 0);
        unsigned char *q = mmap(NULL, 128, PROT_READ | PROT_WRITE, MAP_SHARED, b, 0);
        if (p == MAP_FAILED || q == MAP_FAILED) return 45;
        p[33] = 12;
        q[34] = 13;
        ok = p[33] == 12 && !q[33] && !p[34] && q[34] == 13;
        if (munmap(p, 128) || munmap(q, 128) || close(a) || close(b)) return 46;'''
    yield 'ASharedMemory_create', 'page offset and bulk writes across a boundary', '''
        size_t page = getpagesize();
        int fd = ASharedMemory_create("offset", page + 19);
        if (fd < 0) return 64;
        unsigned char *a = mmap(NULL, page + 19, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        unsigned char *b = mmap(NULL, 19, PROT_READ | PROT_WRITE, MAP_SHARED, fd, page);
        if (a == MAP_FAILED || b == MAP_FAILED || close(fd)) return 65;
        memset(a + page - 3, 93, 10);
        ok = b != a + page && b[0] == 93 && b[6] == 93 && !b[7] && !a[0];
        memcpy(b + 7, "bytes", 5);
        ok = ok && !memcmp(a + page + 7, "bytes", 5);
        if (munmap(a, page + 19) || munmap(b, 19)) return 66;'''
    yield 'ASharedMemory_create', 'private views start zeroed and isolate writes at both offsets', '''
        size_t page = getpagesize();
        int fd = ASharedMemory_create("private", 2 * page);
        if (fd < 0) return 67;
        volatile unsigned char *a = mmap(NULL, 2 * page, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (a == MAP_FAILED) return 68;
        a[71] = 53;
        a[page + 5] = 61;
        volatile unsigned char *b = mmap(NULL, 2 * page, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0);
        volatile unsigned char *c = mmap(NULL, page, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, page);
        if (b == MAP_FAILED || c == MAP_FAILED || close(fd)) return 69;
        ok = !b[71] && !b[page + 5] && !c[5];
        b[71] = 99;
        c[5] = 77;
        ok = ok && a[71] == 53 && a[page + 5] == 61 && !b[page + 5];
        a[71] = 45;
        a[page + 5] = 9;
        ok = ok && b[71] == 99 && !b[page + 5] && c[5] == 77;
        if (munmap((void *)a, 2 * page) || munmap((void *)b, 2 * page) ||
            munmap((void *)c, page)) return 70;'''
    yield 'ASharedMemory_create', 'two simultaneous views retain writes across unmap', '''
        int fd = ASharedMemory_create("views", 128);
        int other = dup(fd);
        if (fd < 0 || other < 0) return 47;
        volatile unsigned char *a = mmap(NULL, 128, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        volatile unsigned char *b = mmap(NULL, 128, PROT_READ | PROT_WRITE, MAP_SHARED, other, 0);
        if (a == MAP_FAILED || b == MAP_FAILED || a == b) return 48;
        a[15] = 17;
        b[127] = 199;
        ok = a[127] == 199 && b[15] == 17;
        if (munmap((void *)a, 128) || close(other)) return 49;
        b[15] = 84;
        if (munmap((void *)b, 128)) return 50;
        unsigned char *c = mmap(NULL, 128, PROT_READ, MAP_SHARED, fd, 0);
        if (c == MAP_FAILED) return 51;
        ok = ok && c[15] == 84 && c[127] == 199;
        if (munmap(c, 128) || close(fd)) return 52;'''
    for size in (1, 200, 4095, 4096, 4097, 16397):
        yield 'ASharedMemory_getSize', f'exact byte count through dup {size}', f'''
            int fd = ASharedMemory_create("sized", {size}), other = dup(fd);
            if (fd < 0 || other < 0) return 53;
            ok = ASharedMemory_getSize(fd) == {size};
            if (close(fd)) return 54;
            ok = ok && ASharedMemory_getSize(other) == {size};
            if (close(other)) return 55;'''
    yield 'ASharedMemory_getSize', 'invalid descriptor', 'ok = ASharedMemory_getSize(-1) == 0;'
    yield 'ASharedMemory_getSize', 'pipe is not shared memory', '''
        int p[2];
        if (pipe(p)) return 56;
        ok = !ASharedMemory_getSize(p[0]) && !ASharedMemory_getSize(p[1]);
        if (close(p[0]) || close(p[1])) return 57;'''
    yield 'ASharedMemory_setProt', 'invalid descriptor', '''
        errno = 0;
        ok = ASharedMemory_setProt(-1, PROT_READ) == -1 && errno != 0;'''
    yield 'ASharedMemory_setProt', 'preserve mapped writer and deny new writers through duplicates', '''
        int fd = ASharedMemory_create("protected", 128), other = dup(fd);
        if (fd < 0 || other < 0) return 58;
        unsigned char *p = mmap(NULL, 128, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (p == MAP_FAILED || ASharedMemory_setProt(other, PROT_READ)) return 59;
        p[16] = 183;
        unsigned char *q = mmap(NULL, 128, PROT_READ, MAP_SHARED, other, 0);
        if (q == MAP_FAILED) return 60;
        ok = q[16] == 183 && blocked(fd, PROT_READ | PROT_WRITE) && blocked(other, PROT_WRITE);
        if (munmap(p, 128) || munmap(q, 128) || close(fd) || close(other)) return 61;'''
    yield 'ASharedMemory_setProt', 'new views cannot restore removed write access', '''
        int fd = ASharedMemory_create("ceiling", 128);
        if (fd < 0 || ASharedMemory_setProt(fd, PROT_READ)) return 71;
        unsigned char *p = mmap(NULL, 128, PROT_READ, MAP_SHARED, fd, 0);
        if (p == MAP_FAILED || close(fd)) return 72;
        errno = 0;
        ok = mprotect(p, 128, PROT_READ | PROT_WRITE) == -1 && errno == EACCES && !p[0];
        if (munmap(p, 128)) return 73;'''
    yield 'ASharedMemory_setProt', 'only monotonic changes including PROT_NONE', '''
        int fd = ASharedMemory_create(NULL, 128), other = dup(fd);
        if (fd < 0 || other < 0) return 62;
        ok = !ASharedMemory_setProt(fd, PROT_READ) && !ASharedMemory_setProt(other, PROT_READ);
        errno = 0;
        ok = ok && ASharedMemory_setProt(other, PROT_READ | PROT_WRITE) == -1 && errno != 0 &&
            blocked(fd, PROT_WRITE) && !ASharedMemory_setProt(fd, PROT_NONE) &&
            blocked(other, PROT_READ) && ASharedMemory_getSize(other) == 128;
        if (close(fd) || close(other)) return 63;'''
