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


def run(*args):
    return subprocess.check_output(args, text=True, cwd=ROOT, timeout=60)


def main():
    expected = run('getconf', 'PAGESIZE').strip() + ' ' + run('getconf', 'CLK_TCK') + 'protected\n'
    with tempfile.TemporaryDirectory(prefix='shm-views-') as scratch:
        root = Path(scratch)
        source, image, binary = root / 'main.c', root / 'main.zx', root / 'main'
        source.write_text(MAIN)
        (root / 'access.c').write_text(ACCESS)
        run(COMPILER, 'source', source, '-o', image)
        run(COMPILER, 'build', image, '--target', 'native', '-o', binary)
        for name, args in [('ZX', [ROOT / 'build/ziran-run', image]), ('native', [binary]),
                           ('portable', ['node', ROOT / 'tests/coverage/portable.ts', image])]:
            actual = run(*args)
            if actual != expected:
                raise ValueError(f'{name} expected {expected!r}, got {actual!r}')
            print(name, 'shared views and write protection passed', flush=True)


if __name__ == '__main__':
    main()
