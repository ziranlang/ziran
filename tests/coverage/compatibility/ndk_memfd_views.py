"""Compare shared mappings of anonymous files with static Bionic on both x86 ABIs."""

import sys

import ndk_io
import ndk_mappings

SUITES = (sys.modules[__name__],)
INPUTS = (ndk_io, ndk_mappings)
MODULE_INPUTS = ndk_mappings.MODULE_INPUTS
LIBRARIES = {}


def declarations():
    yield '''#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#define RW (PROT_READ | PROT_WRITE)
static int denied(int fd, size_t page) {
    errno = 0;
    void *p = mmap(NULL, page, RW, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) return errno == EPERM;
    munmap(p, page);
    return 0;
}'''


def checks():
    start = '''
        size_t page = getpagesize();
        int fd = memfd_create("views", MFD_CLOEXEC | MFD_ALLOW_SEALING);
        if (fd < 0 || ftruncate(fd, page * 2)) return 41;'''
    end = '''
        if (close(fd)) return 42;'''
    yield 'mmap', 'shared writes, ordinary IO and offset alias', start + '''
        char *a = mmap(NULL, 2 * page, RW, MAP_SHARED, fd, 0);
        char *b = mmap(NULL, page, RW, MAP_SHARED, fd, page);
        if (a == MAP_FAILED || b == MAP_FAILED) return 43;
        memcpy(a + page - 2, "abcdefg", 7);
        b[2] = 'X';
        char data[7];
        ok = !memcmp(b, "cdXfg", 5) && pread(fd, data, 7, page - 2) == 7 && !memcmp(data, "abcdXfg", 7) &&
             pwrite(fd, "PQ", 2, page + 1) == 2 && !memcmp(a + page, "cPQfg", 5) && !memcmp(b, "cPQfg", 5);
        if (munmap(b, page) || munmap(a, page * 2)) return 44;''' + end
    yield 'mmap', 'last partial page stays outside file size', start + '''
        if (ftruncate(fd, 17)) return 45;
        unsigned char *a = mmap(NULL, page, RW, MAP_SHARED, fd, 0);
        unsigned char *b = mmap(NULL, page, PROT_READ, MAP_SHARED, fd, 0);
        if (a == MAP_FAILED || b == MAP_FAILED) return 46;
        ok = a[16] == 0 && a[17] == 0 && b[page - 1] == 0;
        a[16] = 43; a[17] = 55; a[page - 1] = 73;
        unsigned char data[4] = {0};
        ok = ok && b[16] == 43 && b[17] == 55 && b[page - 1] == 73 && lseek(fd, 0, SEEK_END) == 17 &&
             pread(fd, data, 4, 16) == 1 && data[0] == 43 && !data[1];
        if (munmap(b, page) || munmap(a, page)) return 47;''' + end
    yield 'mmap', 'small sealed file maps its entire last page', '''
        size_t page = getpagesize();
        int fd = memfd_create("short", MFD_ALLOW_SEALING);
        if (fd < 0 || write(fd, "abc", 3) != 3 || fcntl(fd, F_ADD_SEALS, F_SEAL_GROW)) return 48;
        char *p = mmap(NULL, page, RW, MAP_SHARED, fd, 0);
        if (p == MAP_FAILED) return 49;
        ok = !memcmp(p, "abc", 3) && !p[3] && !p[page - 1] && lseek(fd, 0, SEEK_END) == 3;
        if (munmap(p, page)) return 50;''' + end
    yield 'ftruncate', 'regrow clears the discarded bytes in a live view', start + '''
        char *p = mmap(NULL, page * 2, RW, MAP_SHARED, fd, 0);
        if (p == MAP_FAILED) return 51;
        p[4] = 17; p[5] = 29; p[page + 7] = 31;
        ok = !ftruncate(fd, 5) && p[4] == 17 && !p[5] && !ftruncate(fd, 2 * page) &&
             p[4] == 17 && !p[5] && !p[page + 7];
        if (munmap(p, 2 * page)) return 52;''' + end
    yield 'ftruncate', 'growing an initially empty file updates existing views', '''
        size_t page = getpagesize();
        int fd = memfd_create("growth", 0);
        if (fd < 0) return 53;
        char *p = mmap(NULL, page * 4, RW, MAP_SHARED, fd, 0);
        if (p == MAP_FAILED || ftruncate(fd, 1)) return 54;
        p[0] = 7;
        if (ftruncate(fd, page * 4)) return 55;
        char byte = 0;
        p[page * 4 - 1] = 91;
        ok = p[0] == 7 && !p[page] && pread(fd, &byte, 1, page * 4 - 1) == 1 && byte == 91;
        if (munmap(p, 4 * page)) return 56;''' + end
    # The mapped bytes after EOF are outside pread until a later extension.
    # Shrinking or truncating to the same size discards the unused suffix.
    for name, label, operation, expected in (
            ('ftruncate', 'extend directly', 'ftruncate(other, page * 2)', (21, 77, 51, 90)),
            ('ftruncate', 'shrink inside page then extend', 'ftruncate(other, 5) || ftruncate(other, page)',
             (21, 0, 0, 0)),
            ('ftruncate', 'shrink to zero then extend', 'ftruncate(other, 0) || ftruncate(other, page)',
             (0, 0, 0, 0)),
            ('ftruncate', 'repeat length then extend', 'ftruncate(other, 11) || ftruncate(other, page)',
             (21, 77, 0, 0)),
            ('pwrite', 'grow through positioned write', 'pwrite(other, "x", 1, page + 1) != 1',
             (21, 77, 51, 90)),
            ('madvise', 'drop view then extend', 'madvise(a, page, MADV_DONTNEED) || ftruncate(other, page)',
             (21, 77, 51, 90))):
        x, y, z, last = expected
        yield name, 'dirty partial page, ' + label, start + f'''
            int other = dup(fd);
            if (other < 0 || ftruncate(fd, 11)) return 64;
            unsigned char *a = mmap(NULL, 2 * page, RW, MAP_SHARED, fd, 0);
            unsigned char *b = mmap(NULL, page, PROT_READ, MAP_SHARED, other, 0);
            if (a == MAP_FAILED || b == MAP_FAILED) return 65;
            a[1] = 21; a[9] = 77; a[14] = 51; a[page - 1] = 90;
            unsigned char bytes[16] = {{0}};
            ok = b[14] == 51 && b[page - 1] == 90 && pread(fd, bytes, sizeof bytes, 0) == 11 && !bytes[14];
            if ({operation}) return 66;
            ok = ok && pread(fd, bytes, sizeof bytes, 0) == 16 && bytes[1] == {x} && bytes[9] == {y} &&
                 bytes[14] == {z} && !memcmp(bytes, a, 16) && !memcmp(a, b, page) && a[page - 1] == {last};
            if (close(other) || munmap(a, 2 * page) || munmap(b, page)) return 67;''' + end
    for prot in ('PROT_READ', 'RW'):
        yield 'fcntl', 'write seal waits for last shared page ' + prot, start + f'''
            char *p = mmap(NULL, page * 2, {prot}, MAP_SHARED, fd, 0);
            if (p == MAP_FAILED || munmap(p, page)) return 57;
            errno = 0;
            ok = fcntl(fd, F_ADD_SEALS, F_SEAL_WRITE) == -1 && errno == EBUSY && !fcntl(fd, F_GET_SEALS);
            if (munmap(p + page, page)) return 58;
            ok = ok && !fcntl(fd, F_ADD_SEALS, F_SEAL_WRITE) && denied(fd, page);''' + end
    yield 'fcntl', 'future write seal preserves existing writable view', start + '''
        char *p = mmap(NULL, page, RW, MAP_SHARED, fd, 0);
        if (p == MAP_FAILED || fcntl(fd, F_ADD_SEALS, F_SEAL_FUTURE_WRITE)) return 59;
        p[3] = 'X';
        char byte = 0;
        ok = denied(fd, page) && pread(fd, &byte, 1, 3) == 1 && byte == 'X' &&
             pwrite(fd, "y", 1, 3) == -1 && errno == EPERM && p[3] == 'X';
        if (munmap(p, page)) return 60;''' + end
    for seal in ('F_SEAL_WRITE', 'F_SEAL_FUTURE_WRITE'):
        yield 'mprotect', 'no write upgrade on new shared view ' + seal, start + f'''
            if (fcntl(fd, F_ADD_SEALS, {seal})) return 61;
            char *a = mmap(NULL, page, PROT_READ, MAP_SHARED, fd, 0);
            char *b = mmap(NULL, page, RW, MAP_PRIVATE, fd, 0);
            if (a == MAP_FAILED || b == MAP_FAILED) return 62;
            b[0] = 73;
            errno = 0;
            ok = mprotect(a, page, RW) == -1 && errno == EACCES && !a[0] && b[0] == 73;
            if (munmap(a, page) || munmap(b, page)) return 63;''' + end


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)


if __name__ == '__main__':
    from ndk_children import observe
    from ndk_libc_reference import verify

    observe(lambda: verify(sys.modules[__name__]))
