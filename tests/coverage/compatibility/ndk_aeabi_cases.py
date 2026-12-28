"""ARM EABI memory helpers, including byte tails at each guaranteed alignment."""


SIGNATURES = {
    'cpy': 'void *, const void *, size_t',
    'move': 'void *, const void *, size_t',
    'clr': 'void *, size_t',
    'set': 'void *, size_t, int',
}


def declarations():
    # The NDK exports the ARM runtime ABI without providing C prototypes.
    yield '#ifdef __BIONIC__'
    for op, args in SIGNATURES.items():
        for suffix in ('', '4', '8'):
            yield f'extern void __aeabi_mem{op}{suffix}({args});'
    yield '#else\n#include <__aeabi.h>\n#endif'
    yield '''
static unsigned long long first[24], second[24];
static unsigned char *a = (unsigned char *)first, *b = (unsigned char *)second;
static unsigned char pattern(int i, int seed) {
    return (unsigned char)(i * 37 + seed);
}
static void reset_bytes(void) {
    for (int i = 0; i < 192; ++i) {
        a[i] = pattern(i, 13);
        b[i] = pattern(i, 101);
    }
}
/* Recompute every byte from its original position, including overlapping
   source regions and both guards. Never use another memory helper as oracle. */
static int verify_bytes(int dst, int src, int length, int seed, int fill) {
    for (int i = 0; i < 192; ++i) {
        unsigned char want = pattern(i, 13);
        if (i >= dst && i < dst + length) {
            want = seed ? pattern(src + i - dst, seed) : (unsigned char)fill;
        }
        if (a[i] != want || b[i] != pattern(i, 101)) return 0;
    }
    return 1;
}'''


def checks():
    for suffix, dst, src in [('', 9, 19), ('4', 12, 20), ('8', 16, 24)]:
        for op in SIGNATURES:
            name = '__aeabi_mem' + op + suffix
            for n in (0, 1, 3, 4, 7, 8, 15, 16, 31, 32, 33, 63, 72, 127):
                if op == 'move':
                    for to, start in [(dst, src), (src, dst), (dst, dst)]:
                        yield name, f'{start} to {to}, {n} bytes', (
                            f'reset_bytes(); {name}(a+{to}, a+{start}, {n}); '
                            f'ok=verify_bytes({to}, {start}, {n}, 13, 0);')
                elif op == 'cpy':
                    yield name, f'separate buffers, {n} bytes', (
                        f'reset_bytes(); {name}(a+{dst}, b+{src}, {n}); '
                        f'ok=verify_bytes({dst}, {src}, {n}, 101, 0);')
                else:
                    for value in ((0,) if op == 'clr' else (-2, 0, 0x1a5)):
                        arg = '' if op == 'clr' else f', {value}'
                        yield name, f'fill {value}, {n} bytes', (
                            f'reset_bytes(); {name}(a+{dst}, {n}{arg}); '
                            f'ok=verify_bytes({dst}, 0, {n}, 0, {value});')
