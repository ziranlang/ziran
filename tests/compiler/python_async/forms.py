"""Every expression that may contain an await, and the order it runs in."""
import asyncio

log = []


async def step(value):
    log.append(value)
    await asyncio.sleep(0)
    log.append(-value if isinstance(value, int) else value)
    return value


def plain(value):
    log.append(('plain', value))
    return value


def show(name, value):
    print(name, value, log)
    log.clear()


class Box:
    def __init__(self):
        self.v = 1


async def main():
    global log
    show('list', [plain(0), await step(1), plain(2)])
    show('list comp', [await step(i) for i in range(1, 3)])
    show('list comp if', [i for i in range(4) if await step(i) % 2])
    show('list comp iter', [i + 1 for i in await step([1, 2])])
    show('nested comp', [[await step(i * j) for j in (1, 2)] for i in (1, 3)])
    show('two loops', [(i, j) for i in (1, 2) for j in await step([i, 5])])
    show('set comp', sorted({await step(i % 2) for i in range(1, 4)}))
    show('dict comp', {await step(i): await step(i + 10) for i in (1, 2)})
    show('dict', {plain('a'): await step(1), await step('b'): plain(2)})
    show('dict merge', {**await step({'x': 1}), 'y': await step(2)})
    show('big dict', {i: v for i, v in {
        1: await step(1), 2: 2, 3: 3, 4: 4, 5: 5, 6: 6, 7: 7, 8: 8, 9: 9,
        10: 10, 11: 11, 12: 12, 13: 13, 14: 14, 15: 15, 16: 16, 17: 17,
        18: await step(18)}.items() if i in (1, 17, 18)})
    show('set', len({await step(1), plain(2), await step(3)}))
    show('tuple', (plain(1), await step(2), plain(3)))
    show('if else', (await step(1) if await step(0) else await step(2)))
    show('and', await step(1) and await step(0) and await step(3))
    show('or', await step(0) or plain('') or await step(4) or await step(5))
    show('not', not await step(0))
    show('chain', plain(1) < await step(2) < await step(3))
    show('chain stops', plain(5) < await step(2) < await step(3))
    show('in', await step(2) in [plain(1), await step(2)])
    show('f-string', f'{plain(1)}-{await step(2):.1f}-{await step("t")!r}')
    show('slice', [1, 2, 3, 4, 5, 6][await step(1):await step(5):await step(2)])
    show('index', [7, 8, 9][await step(1)])
    show('keywords', dict(a=plain(1), b=await step(2), c=plain(3)))
    show('unpacked', max(*await step([1, 9]), await step(4)))
    show('minus', plain(10) - await step(3) * plain(2) - await step(1))
    f = lambda x, y=await step(6), *, z=await step(7): x + y + z
    show('lambda default', (f(1), f(1, 1, z=1)))
    show('and in list', [await step(i) and await step(i + 1) for i in (0, 1)])
    if (w := await step(8)) > 1:
        show('walrus', w)
    values = [1, 2]
    values[await step(0)] = await step(5)
    show('item', values)
    values[plain(1)] += await step(3)
    show('item +=', values)
    box = Box()
    box.v += await step(2)
    show('attribute +=', box.v)
    total = 5
    total += await step(4)
    show('+=', total)
    a, (b, c) = await step([1, [2, 3]])
    show('unpack', (a, b, c))
    with_later = await step(0) or step(9)
    show('unawaited', type(with_later).__name__ != 'int')
    show('awaited later', await with_later)
    try:
        await with_later
    except RuntimeError as error:
        show('twice', error)
    try:
        show('never', [10 // await step(i) for i in (1, 0)])
    except ZeroDivisionError:
        show('raised', 'in comprehension')
    try:
        show('never', {'a': await step(1), 'b': plain(1) // await step(0)})
    except ZeroDivisionError:
        show('raised', 'in dict')


asyncio.run(main())
