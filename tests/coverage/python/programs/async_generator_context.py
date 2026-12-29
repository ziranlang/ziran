# Covers: AsyncFor AsyncWith stdlib.contextlib.aclosing stdlib.contextlib.asynccontextmanager
import asyncio
from contextlib import asynccontextmanager, aclosing


async def stream():
    try:
        yield 3
        yield 7
    finally:
        await asyncio.sleep(0)
        print('done')


@asynccontextmanager
async def resource(mode):
    try:
        if mode == 'empty':
            return
        try:
            yield 1
        except KeyError:
            yield 2
        if mode == 'repeat':
            yield 3
    finally:
        await asyncio.sleep(0)
        print('end', mode)


async def main():
    async with aclosing(stream()) as g:
        async for value in g:
            print(value)
            break
    async for value in stream():
        print(value)
    for mode in ('empty', 'repeat', 'reraised', 'again', 'cancel'):
        try:
            async with resource(mode) as value:
                print(value)
                if mode == 'reraised':
                    raise StopAsyncIteration('body')
                if mode == 'again':
                    raise KeyError('bad')
                if mode == 'cancel':
                    raise asyncio.CancelledError('cancelled')
        except BaseException as error:
            print(type(error).__name__, str(error))


asyncio.run(main())
