"""Exercise C shared mappings across translation units and through a signal handler."""

from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'build/ziran-compile'

# The second unit does not include sys/shm.h or call any IPC function.
ACCESS = r'''
#include <string.h>
int exchange(unsigned char *dst, const unsigned char *src) {
    if (src[11] != 42) return 0;
    memset(dst + 12, 37, 5);
    return src[16] == 37;
}
'''
MAIN = r'''
#include <sys/shm.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <ziran_value.h>
int exchange(unsigned char *, const unsigned char *);
static void fault(int sig) {
    if (sig == SIGSEGV) puts("protected");
    exit(0);
}
int main(void) {
    (void)zxv_import("./access.c", "exchange");
    int id = shmget(IPC_PRIVATE, 32, 0600);
    unsigned char *a = shmat(id, NULL, 0), *b = shmat(id, NULL, SHM_RDONLY);
    if (id < 0 || a == (void *)-1 || b == (void *)-1 || a == b) return 1;
    if ((uintptr_t)a % SHMLBA || (uintptr_t)b % SHMLBA) return 2;
    a[11] = 42;
    if (!exchange(a, b) || a[16] != 37) return 3;
    if (shmctl(id, IPC_RMID, NULL) || shmdt(a) || b[16] != 37) return 4;
    if (memset(b, 0, 0) != b) return 5;
    printf("%d %ld\n", getpagesize(), sysconf(_SC_CLK_TCK));
    signal(SIGSEGV, fault);
    b[3] = 99;
    return 6;
}
'''


# Use both kinds of mapping in the same program. The imported function does
# the actual cross-page write and has no mapping or signal declarations.
MIXED = r'''
#include <sys/mman.h>
#include <sys/shm.h>
#include <signal.h>
#include <setjmp.h>
#include <stdio.h>
#include <ziran_value.h>
int exchange(unsigned char *, const unsigned char *);
static sigjmp_buf recovery;
static stack_t alternate;
static void recover(int sig) {
    volatile unsigned char local = 0;
    uintptr_t offset = (uintptr_t)&local - (uintptr_t)alternate.ss_sp;
    if (sig != SIGSEGV || offset >= alternate.ss_size) abort();
    siglongjmp(recovery, 1);
}
int main(void) {
    (void)zxv_import("./access.c", "exchange");
    size_t n = getpagesize();
    unsigned char *p = mmap(NULL, 3*n, PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
    int id = shmget(IPC_PRIVATE, 32, 0600);
    unsigned char *a = shmat(id, NULL, 0), *b = shmat(id, NULL, SHM_RDONLY);
    if (p == MAP_FAILED || id < 0 || a == (void *)-1 || b == (void *)-1) return 1;
    a[11] = 42;
    if (!exchange(a, b) || !exchange(p+n-14, b)) return 2;
    unsigned char v[3];
    if (mincore(p, 3*n, v) || !v[0] || !v[1] || v[2] || p[n-2] != 37 || p[n+2] != 37) return 3;
    alternate.ss_size = 128*1024;
    alternate.ss_sp = malloc(alternate.ss_size);
    struct sigaction action = {0};
    action.sa_flags = SA_ONSTACK;
    action.sa_handler = recover;
    if (!alternate.ss_sp || sigaltstack(&alternate, NULL) || sigaction(SIGSEGV, &action, NULL)) return 4;
    if (mprotect(p+n, n, PROT_READ)) return 5;
    if (!sigsetjmp(recovery, 1)) {
        exchange(p+n-14, b);
        return 6;
    }
    stack_t off = {.ss_flags = SS_DISABLE};
    if (sigaltstack(&off, NULL) || munmap(p, 3*n)) return 7;
    free(alternate.ss_sp);
    if (shmctl(id, IPC_RMID, NULL) || shmdt(a) || b[16] != 37 || shmdt(b)) return 8;
    puts("mixed");
    return 0;
}
'''


def run(*args):
    return subprocess.check_output(args, text=True, cwd=ROOT, timeout=60)


def check(program, expected, label):
    with tempfile.TemporaryDirectory(prefix='shm-views-') as scratch:
        root = Path(scratch)
        source, image, binary = root / 'main.c', root / 'main.zx', root / 'main'
        source.write_text(program)
        (root / 'access.c').write_text(ACCESS)
        run(COMPILER, 'source', source, '-o', image)
        run(COMPILER, 'build', image, '--target', 'native', '-o', binary)
        for name, args in [('ZX', [ROOT / 'build/ziran-run', image]), ('native', [binary]),
                           ('portable', ['node', ROOT / 'tests/coverage/portable.ts', image])]:
            actual = run(*args)
            if actual != expected:
                raise ValueError(f'{name} expected {expected!r}, got {actual!r}')
            print(name, label, 'passed', flush=True)


def main():
    expected = run('getconf', 'PAGESIZE').strip() + ' ' + run('getconf', 'CLK_TCK') + 'protected\n'
    check(MAIN, expected, 'shared views and write protection')
    check(MIXED, 'mixed\n', 'shared views, private pages and alternate signal stack')


if __name__ == '__main__':
    main()
