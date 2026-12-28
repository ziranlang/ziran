"""Check Bionic's legacy ARM word operations, including their return conventions."""


def declarations():
    # The NDK keeps these ABI symbols in ARM libc after retiring sys/atomics.h.
    yield '''#ifdef __BIONIC__
extern int __atomic_cmpxchg(int, int, volatile int *);
extern int __atomic_swap(int, volatile int *);
extern int __atomic_inc(volatile int *);
extern int __atomic_dec(volatile int *);
#else
#include <sys/atomics.h>
#endif'''


def checks():
    for start, replacement in [(0, -1), (-1, 0), (1, 1), (-37, 52),
                               (2147483647, -2147483648), (-2147483648, 2147483647)]:
        # Keep the expectations independent of C signed overflow and the guest
        # word size. The operation may change only the middle int.
        setup = f'''
            volatile int cells[3] = {{0x13579bdf, {start}, -7654321}};
            volatile int *word = cells + 1;
            errno = EDOM;'''
        guards = '''
            ok = ok && cells[0] == 0x13579bdf && cells[2] == -7654321 && errno == EDOM;'''
        for name, delta in [('__atomic_inc', 1), ('__atomic_dec', -1)]:
            result = (start + delta + 2**31) % 2**32 - 2**31
            yield name, f'{start} returns the old word and stores {result}', setup + f'''
                int old = {name}(word);
                ok = old == {start} && cells[1] == {result};''' + guards
        yield '__atomic_swap', f'exchange {start} for {replacement} and back', setup + f'''
            int old = __atomic_swap({replacement}, word);
            ok = old == {start} && cells[1] == {replacement};
            int next = __atomic_swap(old, word);
            ok = ok && next == {replacement} && cells[1] == {start};''' + guards
        yield '__atomic_cmpxchg', f'match {start} and store {replacement}', setup + f'''
            int status = __atomic_cmpxchg({start}, {replacement}, word);
            ok = status == 0 && cells[1] == {replacement};''' + guards
        mismatch = -1 - start
        yield '__atomic_cmpxchg', f'reject {mismatch} when the word is {start}', setup + f'''
            int status = __atomic_cmpxchg({mismatch}, {mismatch}, word);
            ok = status == 1 && cells[1] == {start};''' + guards
