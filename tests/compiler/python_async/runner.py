"""Functions that call asyncio.run() behave like any other function."""
import asyncio
import asyncio as aio
import time
from asyncio import run as start, sleep


async def later(x):
    await sleep(0)
    if x < 0:
        raise ValueError(f'bad {x}')
    return x * 2


def simple(x):
    return asyncio.run(later(x))


def nothing():
    aio.run(later(1))


def twice(x, *rest, scale=1, **more):
    return simple(x) * scale + len(rest) + len(more)


def down(n):
    return 0 if n == 0 else start(later(n)) + down(n - 1)


def even(n):
    return True if n == 0 else odd(n - 1)


def odd(n):
    return simple(0) != 0 if n == 0 else even(n - 1)


def guarded(x):
    try:
        return simple(x)
    except ValueError as error:
        return f'caught {error}'
    finally:
        print('finally', x)


def loops():
    out = []
    for i in range(5):
        if simple(i) == 2:
            continue
        if i == 4:
            break
        out.append(simple(i))
    else:
        out.append('else')
    while simple(len(out)) < 10:
        out.append(0)
    return out


def early(x):
    if x:
        return
    return simple(3), [simple(i) for i in range(3)], {i: simple(i) for i in (1, 2)}


def inner():
    def add(a, b):
        return a + b
    return add(simple(1), simple(2)), (lambda v: v + 1)(simple(3))


def makes_coroutine():
    simple(1)
    return later(20)


def nested_run():
    async def outer():
        task = later(1)
        try:
            asyncio.run(task)
        except RuntimeError as error:
            return f'{type(error).__name__}: {error}', await task
    return asyncio.run(outer())


def waits():
    begin = time.time()
    result = asyncio.run(sleep(0.03, 'slept'))
    return result, time.time() - begin > 0.0299


def default(x=simple(4)):
    return x


async def ordered():
    out = []
    first, second = later(1), later(2)
    out.append(await second)
    out.append(await first)
    await sleep(0.01)
    out.append(await sleep(0, result='r'))
    out.append(await sleep(-1, 'n'))
    out.append(await sleep(True and 0.001))
    for delay in (float('nan'), 'x'):
        try:
            await sleep(delay)
        except (ValueError, TypeError) as error:
            out.append(f'{type(error).__name__}: {error}')
    return out


def main():
    print(simple(1), nothing(), twice(1), twice(1, 2, 3, scale=5, k=1), down(4))
    print(simple(1) + simple(2) * simple(3), -simple(1), not simple(0), str(simple(5)))
    print(simple(1) and simple(0) or simple(7), 1 < simple(1) < 3, f'{simple(8)}!')
    print(even(4), even(3), guarded(1), guarded(-1), loops(), early(1), early(0))
    print(inner(), nested_run(), waits(), default(), asyncio.run(ordered()))
    print(asyncio.run(makes_coroutine()))
    try:
        asyncio.run(5)
    except ValueError as error:
        print(error)
    x = 1
    x += simple(1)
    print(x)
    return x


print('start')
if __name__ == '__main__':
    result = main()
    print('done', result)
print('end')
