"""Exact Bionic sequences, buffer sizes and suspended generator positions."""


def declarations():
    return ['#include <stdint.h>']


def sequence(seed, size, count):
    if size < 32:
        for _ in range(count):
            seed = (1103515245 * seed + 12345) % (1 << 31)
            yield seed
        return
    degree, lag = (7, 3) if size < 64 else (15, 1) if size < 128 else (31, 3) if size < 256 else (63, 1)
    words = [seed]
    for _ in range(degree - 1):
        signed = words[-1] if words[-1] < 1 << 31 else words[-1] - (1 << 32)
        words.append((16807 * signed) % 2147483647 or 2147483647)
    for i in range(10 * degree + count):
        j = (i + lag) % degree
        words[j] = (words[i % degree] + words[j]) % (1 << 32)
        if i >= 10 * degree:
            yield words[j] >> 1


def checks():
    yield 'random', 'initial state and range', 'ok = RAND_MAX == 2147483647 && random() == 1804289383L;'
    for seed in (0, 1, 1234567, 2147483647, 2147483648, 4294967295):
        expected = list(sequence(seed, 128, 6))
        draws = ' && '.join(f'{"rand" if i%2 else "random"}() == {v}L' for i, v in enumerate(expected))
        yield 'srandom', f'seed {seed}, interleaved rand and random', f'srandom({seed}U); ok = {draws};'
        yield 'random', f'srand({seed}), sixth value', (
            f'srand({seed}U); for (int i=0; i<5; i++) random(); ok = random() == {expected[5]}L;')
        state = (seed * 1103515245 + 12345) % (1 << 32)
        yield 'random', f'rand_r({seed}) leaves the shared state alone', (
            f'unsigned local={seed}U; srandom({seed}U); ok = rand_r(&local) == {state % (1<<31)} && '
            f'local == {state}U && random() == {expected[0]}L;')
    for size in (0, 1, 7):
        yield 'initstate', f'reject {size} bytes', f'''
            uint32_t buf[2] = {{81, 92}}; srandom(1);
            ok = !initstate(2, (char *)buf, {size}) && buf[0] == 81 && buf[1] == 92 && random() == 1804289383L;'''
    for size in (8, 31, 32, 63, 64, 127, 128, 255, 256, 320):
        mode = sum(size >= threshold for threshold in (32, 64, 128, 256))
        words = (2, 8, 16, 32, 64)[mode]
        a, b, c = sequence(1, size, 3)
        yield 'initstate', f'{size} bytes, state type {mode}', f'''
            uint32_t buf[81]; memset(buf,0xa5,sizeof buf);
            char *prev = initstate(1,(char *)buf,{size});
            if (!prev) return 2;
            ok = buf[0] == {mode} && buf[{words}] == 0xa5a5a5a5U && random() == {a}L && random() == {b}L;
            if (setstate(prev) != (char *)buf) return 3;'''
        yield 'setstate', f'suspend after two draws, {size} bytes', f'''
            uint32_t buf[81], other[32];
            char *prev = initstate(1,(char *)buf,{size});
            if (!prev) return 2;
            ok = random() == {a}L && random() == {b}L;
            char *saved = initstate(1234567,(char *)other,sizeof other);
            if (saved != (char *)buf) return 3;
            ok = ok && buf[0] == {mode + 10 if mode else 0} && random() == 1595124304L;
            if (setstate(saved) != (char *)other) return 4;
            ok = ok && random() == {c}L;
            if (setstate(prev) != (char *)buf) return 5;'''
