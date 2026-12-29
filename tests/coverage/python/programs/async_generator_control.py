# Covers: stdlib.types.AsyncGeneratorType
# Calls: stdlib.types.AsyncGeneratorType.asend stdlib.types.AsyncGeneratorType.athrow stdlib.types.AsyncGeneratorType.aclose
import asyncio
import types
import warnings


async def exchange():
    print('entered')
    try:
        value = yield 'ready'
        try:
            yield value * 2
        except KeyError as error:
            print('caught', str(error))
            yield 'retry'
    finally:
        await asyncio.sleep(0)
        print('cleaned')


async def show(action):
    try:
        print('result', await action)
    except BaseException as error:
        print(type(error).__name__, str(error))


async def accumulate():
    total = 0
    try:
        while True:
            try:
                delta = yield total
            except LookupError:
                continue
            total += delta
    finally:
        await asyncio.sleep(0)
        print('final total', total)


async def finish_later(label):
    try:
        yield label
    finally:
        await asyncio.sleep(0)
        value = yield 'cleaning'
        await asyncio.sleep(0)
        print('finished', label, value)


async def check_finalizers():
    left = finish_later('left')
    right = finish_later('right')
    print(await left.asend(None), await right.asend(None))
    first = KeyError('pending')
    print(await left.athrow(first), await right.athrow(IndexError('other')))
    try:
        await right.athrow(ValueError('replace'))
    except ValueError as error:
        print(str(error))
    try:
        await left.asend(7)
    except KeyError as error:
        print('original', error is first)
    print(await left.aclose(), await right.aclose())


async def main():
    await check_finalizers()
    # Several requests may coexist. Only the one being awaited owns the frame.
    pending = accumulate()
    first = pending.asend(2)
    recover = pending.athrow(LookupError('retry'))
    second = pending.asend(5)
    close = pending.aclose()
    print(await pending.__anext__())
    for request in (second, recover, first, first, close, close):
        await show(request)

    gen = exchange()
    for call, args in ((gen.asend, ()), (gen.asend, (1, 2)), (gen.aclose, (1,))):
        try:
            call(*args)
        except TypeError as error:
            print(str(error))
    for call in (gen.asend, gen.aclose, gen.athrow, gen.__aiter__, gen.__anext__):
        try:
            call(value=1)
        except TypeError as error:
            print(str(error))
    try:
        gen.athrow(value=1)
    except TypeError as error:
        print(str(error))
    first = gen.asend(None)
    print(isinstance(gen, types.AsyncGeneratorType), aiter(gen) is gen)
    await show(gen.asend(4))
    await show(first)
    await show(first)
    await show(gen.athrow(42))
    await show(gen.asend(7))
    retry = gen.athrow(KeyError('missing'))
    await show(retry)
    await show(retry)
    await show(gen.asend(None))
    await show(gen.athrow(ValueError('late')))
    await show(gen.aclose())
    print(await anext(gen, 'done'))
    with warnings.catch_warnings(record=True) as seen:
        warnings.simplefilter('always')
        gen = exchange()
        print(await gen.asend(None))
        await show(gen.athrow(ValueError, 'bad', False))
        await show(gen.athrow(ValueError('first'), 'second'))
        await show(gen.athrow(ValueError, 'legacy'))
        print([str(item.message) for item in seen])
    for mode in ('fresh', 'started'):
        gen = exchange()
        if mode == 'started':
            print(await anext(gen))
        await show(gen.athrow(ValueError(mode)))
        await show(gen.asend(None))
        gen = exchange()
        if mode == 'started':
            print(await gen.__anext__())
        close = gen.aclose()
        await show(close)
        await show(close)
        await show(gen.aclose())
        await show(gen.asend(None))


asyncio.run(main())
