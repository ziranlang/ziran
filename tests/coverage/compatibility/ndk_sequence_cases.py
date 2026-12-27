"""Exercise Bionic's 48-bit linear congruential generators with explicit seeds."""


def declarations():
    return ('#include <stdint.h>',)


def checks():
    def advance(value):
        return (0x5deece66d * value + 11) % (1 << 48)

    def words(value):
        return [(value >> shift) & 65535 for shift in (0, 16, 32)]

    for seed in (0, 1, -1, 1234567):
        state = ((seed & 0xffffffff) << 16) | 0x330e
        for prefix, suffix in [('e', 'd'), ('n', 'l'), ('j', 'm')]:
            local = prefix + 'rand48'
            shared = suffix + 'rand48'
            start = 'unsigned short w[3] = {' + ','.join(map(str, words(state))) + '}; '
            x = state
            expected = []
            for i in range(4):
                x = advance(x)
                if prefix == 'e':
                    expected.append(f' * 281474976710656.0 == {x}.0')
                elif prefix == 'n':
                    expected.append(f' == {x >> 17}L')
                else:
                    expected.append(f' == (int32_t){x >> 16}U')
            values = ' && '.join(f'{local}(w){e}' for e in expected)
            final = ' && '.join(f'w[{i}]=={v}' for i, v in enumerate(words(x)))
            yield local, f'seed {seed}, four draws and final state', start + f'ok = {values} && {final};'
            values = ' && '.join(f'{shared}(){e}' for e in expected)
            yield shared, f'seed {seed}, four draws', f'srand48({seed}); ok = {values};'
        yield 'srand48', f'reseed {seed}', (
            f'srand48({seed}); long a=lrand48(); srand48({seed}); '
            f'ok = a=={advance(state) >> 17}L && lrand48()==a;')
    yield 'seed48', 'return old state and replace all three words', (
        'unsigned short w[]={42,7,1}; srand48(1234567); unsigned short *old=seed48(w); '
        'ok=old && old[0]==0x330e && old[1]==54919 && old[2]==18 && '
        f'lrand48()=={advance(42+(7<<16)+(1<<32)) >> 17}L;')
    yield 'lcong48', 'custom multiplier and increment, reset to defaults', (
        'unsigned short p[]={5,1,2,3,0,0,7}; lcong48(p); '
        'ok = drand48()*281474976710656.0==25770000406.0 && '
        'drand48()*281474976710656.0==77310001225.0; '
        f'srand48(1); ok=ok && lrand48()=={advance(0x1330e) >> 17}L;')
