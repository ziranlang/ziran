"""Exercise Bionic vector transfers within the calling process's own address space."""

import sys

import ndk_io
import ndk_machine
import ndk_mappings

SUITES = (sys.modules[__name__],)
INPUTS = (ndk_io, ndk_machine, ndk_mappings)
MODULE_INPUTS = tuple(dict.fromkeys((*ndk_machine.MODULE_INPUTS, *ndk_mappings.MODULE_INPUTS)))
LIBRARIES = {}


def declarations():
    yield '''#include <fcntl.h>
#include <limits.h>
#include <sys/mman.h>
#include <sys/uio.h>
#include <unistd.h>

/* Both vectors refer only to objects owned by this test. Swap the roles
 * for writev so the same byte-level postconditions check both directions. */
static ssize_t transfer(int writing, pid_t pid, struct iovec *src, unsigned long ns,
                        struct iovec *dst, unsigned long nd, unsigned long flags) {
    if (writing) return process_vm_writev(pid, src, ns, dst, nd, flags);
    return process_vm_readv(pid, dst, nd, src, ns, flags);
}

/* Store through the first element into the second element's length. The
 * kernel must take a snapshot of both tables before it copies the payload. */
static int overlapping_table(int writing, int source) {
    size_t zero = 0;
    char from[] = "abcdef", to[] = "[......]";
    struct iovec src[] = {{&zero, sizeof zero}, {from, 6}};
    struct iovec dst[] = {{NULL, sizeof zero}, {to + 1, 6}};
    size_t *length = source ? &src[1].iov_len : &dst[1].iov_len;
    dst[0].iov_base = length;
    ssize_t n = transfer(writing, getpid(), src, 2, dst, 2, 0);
    return n == (ssize_t)sizeof zero + 6 && !*length && !memcmp(to, "[abcdef]", sizeof to);
}

static int last_slot(int writing) {
    struct iovec *many = calloc(IOV_MAX, sizeof(struct iovec));
    if (!many) return 0;
    char from[] = "#hi#", to[] = "[..]";
    many[IOV_MAX - 1].iov_base = from + 1;
    many[IOV_MAX - 1].iov_len = 2;
    struct iovec dst = {to + 1, 2};
    ssize_t n = transfer(writing, getpid(), many, IOV_MAX, &dst, 1, 0);
    int ok = n == 2 && !memcmp(to, "[hi]", sizeof to) && dst.iov_base == to + 1 && dst.iov_len == 2 &&
             many[IOV_MAX - 1].iov_base == from + 1 && many[IOV_MAX - 1].iov_len == 2;
    free(many);
    return ok;
}

static int shared_views(int writing, int source) {
    size_t page = getpagesize();
    int fd = memfd_create("vectors", MFD_CLOEXEC);
    if (fd < 0 || ftruncate(fd, 2 * page)) return 0;
    char *a = mmap(NULL, page, PROT_READ | PROT_WRITE, MAP_SHARED, fd, page);
    char *b = mmap(NULL, page, PROT_READ | PROT_WRITE, MAP_SHARED, fd, page);
    if (close(fd) || a == MAP_FAILED || b == MAP_FAILED) return 0;
    char local[9];
    memcpy(a + 7, source ? "#ab01cd#" : "[......]", 9);
    memcpy(local, source ? "[......]" : "#ab01cd#", 9);
    struct iovec mapped = {b + 8, 6}, ordinary = {local + 1, 6};
    ssize_t n = source ? transfer(writing, getpid(), &mapped, 1, &ordinary, 1, 0)
                       : transfer(writing, getpid(), &ordinary, 1, &mapped, 1, 0);
    int ok = n == 6 && !memcmp(a + 7, source ? "#ab01cd#" : "[ab01cd]", 9) &&
             !memcmp(local, source ? "[ab01cd]" : "#ab01cd#", 9);
    int first = munmap(a, page);
    return !munmap(b, page) && !first && ok;
}

static int shortened(int writing, int source, int empty) {
    size_t page = getpagesize();
    int fd = memfd_create("shortened", 0);
    if (fd < 0 || ftruncate(fd, page * 2)) return 0;
    char *p = mmap(NULL, page * 2, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) return 0;
    char local[9];
    memcpy(local, source ? "[......]" : "#abcdef#", 9);
    memcpy(p + page - 3, source ? "#abcdef#" : "[......]", 9);
    if (ftruncate(fd, empty ? 0 : page)) return 0;
    struct iovec mapped = {p + page - 2, 6}, ordinary = {local + 1, 6};
    pid_t pid = getpid();
    errno = EDOM;
    ssize_t n = source ? transfer(writing, pid, &mapped, 1, &ordinary, 1, 0)
                       : transfer(writing, pid, &ordinary, 1, &mapped, 1, 0);
    int ok = empty ? n == -1 && errno == EFAULT : n == 2 && errno == EDOM;
    if (ftruncate(fd, 2 * page) || close(fd)) return 0;
    const char *expect = source ? (empty ? "[......]" : "[ab....]") : "#abcdef#";
    ok = ok && !memcmp(local, expect, 9) && !p[page] && !p[page + 3];
    if (empty) ok = ok && !p[page - 3] && !p[page - 2] && !p[page - 1];
    else ok = ok && !memcmp(p + page - 3, source ? "#ab" : "[ab", 3);
    return !munmap(p, page * 2) && ok;
}

static int guarded(int writing, int source, int split, int first) {
    size_t page = getpagesize();
    int rw = PROT_READ | PROT_WRITE;
    char *area = mmap(NULL, page * 2, rw, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (area == MAP_FAILED) return 0;
    char *edge = area + page - 3;
    char other[10];
    memcpy(edge - 1, source ? "!abcdefg?" : "[.......]", 10);
    memcpy(other, source ? "[.......]" : "!abcdefg?", 10);
    struct iovec mapped[] = {{edge, split ? 3 : 7}, {edge + 3, 4}};
    struct iovec ordinary = {other + 1, 7};
    if (mprotect(area + (first ? 0 : page), page, source ? PROT_NONE : PROT_READ)) {
        munmap(area, page * 2);
        return 0;
    }
    pid_t pid = getpid();
    errno = EDOM;
    ssize_t n = source ? transfer(writing, pid, mapped, 1 + split, &ordinary, 1, 0)
                       : transfer(writing, pid, &ordinary, 1, mapped, 1 + split, 0);
    int ok = first ? n == -1 && errno == EFAULT : n == 3 && errno == EDOM;
    if (mprotect(area, page * 2, rw)) ok = 0;
    if (ok) {
        const char *src = source ? edge - 1 : other;
        const char *dst = source ? other : edge - 1;
        ok = !memcmp(src, "!abcdefg?", 10) && !memcmp(dst, first ? "[.......]" : "[abc....]", 10);
    }
    return !munmap(area, page * 2) && ok;
}'''


def checks():
    for writing, name in enumerate(('process_vm_readv', 'process_vm_writev')):
        start = f'''
            int writing = {writing};
            char from[] = "!ABCDEFGHIJ?", to[] = "[..........]";
            struct iovec src[] = {{{{from + 6, 3}}, {{NULL, 0}}, {{from + 1, 4}}, {{from + 9, 2}}}};
            struct iovec dst[] = {{{{to + 1, 1}}, {{to + 5, 4}}, {{NULL, 0}}, {{to + 2, 3}}, {{to + 10, 1}}}};
            pid_t pid = getpid();
            errno = EDOM;'''
        for label, ns, nd, length, expected in (
            ('uneven scatter and gather', 4, 5, 9, '[FCDIGHAB.J]'),
            ('shorter source', 3, 5, 7, '[FCD.GHAB..]'),
            ('shorter destination', 4, 2, 5, '[F...GHAB..]'),
            ('empty source list', 0, 5, 0, '[..........]'),
            ('empty destination list', 4, 0, 0, '[..........]'),
        ):
            yield name, label, start + f'''
                ok = transfer(writing, pid, src, {ns}, dst, {nd}, 0) == {length} && errno == EDOM &&
                     !memcmp(from, "!ABCDEFGHIJ?", sizeof from) && !memcmp(to, "{expected}", sizeof to);'''
        for label, change, args, result, error, expected in (
            ('nonzero flags', '', 'pid, src, 4, dst, 5, 1', -1, 'EINVAL', '[..........]'),
            ('invalid PID', '(void)pid;', '-1, src, 4, dst, 5, 0', -1, 'ESRCH', '[..........]'),
            ('too many local vectors', '', 'pid, src, writing ? IOV_MAX+1 : 4, dst, writing ? 5 : IOV_MAX+1, 0',
             -1, 'EINVAL', '[..........]'),
            ('too many remote vectors', '', 'pid, src, writing ? 4 : IOV_MAX+1, dst, writing ? IOV_MAX+1 : 5, 0',
             -1, 'EINVAL', '[..........]'),
            ('missing source list', '(void)src;', 'pid, NULL, 1, dst, 5, 0', -1, 'EFAULT', '[..........]'),
            ('missing destination list', '(void)dst;', 'pid, src, 4, NULL, 1, 0', -1, 'EFAULT', '[..........]'),
            ('first source inaccessible', 'src[0].iov_base = NULL;', 'pid, src, 4, dst, 5, 0', -1, 'EFAULT', '[..........]'),
            ('first destination inaccessible', 'dst[0].iov_base = NULL;', 'pid, src, 4, dst, 5, 0', -1, 'EFAULT', '[..........]'),
            ('late source fault', 'src[2].iov_base = NULL;', 'pid, src, 4, dst, 5, 0', 3, 'EDOM', '[F...GH....]'),
            ('late destination fault', 'dst[3].iov_base = NULL;', 'pid, src, 4, dst, 5, 0', 5, 'EDOM', '[F...GHAB..]'),
            ('zero length skips missing base', 'src[0].iov_len = 0;', 'pid, src, 2, dst, 5, 0', 0, 'EDOM', '[..........]'),
        ):
            yield name, label, start + f'''
                {change}
                ok = transfer(writing, {args}) == {result} && errno == {error} &&
                     !memcmp(from, "!ABCDEFGHIJ?", sizeof from) && !memcmp(to, "{expected}", sizeof to);'''
        yield name, 'last available vector and unchanged lists', f'ok = last_slot({writing});'
        for source, side in enumerate(('destination', 'source')):
            yield name, f'snapshot overlapping {side} table', f'ok = overlapping_table({writing}, {source});'
            yield name, f'shared {side} after closing file', f'ok = shared_views({writing}, {source});'
            for empty, span in enumerate(('second page', 'entire file')):
                yield name, f'{side} truncated across {span}', f'ok = shortened({writing}, {source}, {empty});'
        for source, side in enumerate(('read-only destination', 'unreadable source')):
            for split, first, where in ((0, 1, 'first page'), (0, 0, 'inside vector'), (1, 0, 'between vectors')):
                yield name, f'{side} on {where}', f'ok = guarded({writing}, {source}, {split}, {first});'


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
