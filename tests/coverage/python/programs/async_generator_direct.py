# Covers: AsyncFunctionDef Await
# Calls: stdlib.types.AsyncGeneratorType.asend stdlib.types.AsyncGeneratorType.aclose
import asyncio


async def stream():
    try:
        value = yield 'ready'
        print('received', value)
        await asyncio.sleep(30)
    finally:
        await asyncio.sleep(0)
        print('cleaned')


async def send_value(gen):
    return await gen.asend(3)


class Alternate:
    async def __anext__(self):
        return 'custom next'

    async def asend(self, value):
        return value + 4

    async def aclose(self):
        return 'custom close'


async def outcomes(error):
    try:
        yield error
        await asyncio.sleep(0)
        raise error
    finally:
        await asyncio.sleep(0)
        print('outcomes cleaned')


async def main():
    gen = stream()
    print(await gen.__anext__())
    work = asyncio.create_task(send_value(gen))
    await asyncio.sleep(0)
    print(gen.ag_running, gen.ag_suspended)
    try:
        await gen.asend(5)
    except RuntimeError as error:
        print(str(error))
    print(work.cancel('direct'))
    try:
        await work
    except asyncio.CancelledError as error:
        print(str(error))
    print(gen.ag_running, gen.ag_suspended)
    print(await gen.aclose())

    gen = stream()
    pending = gen.asend(9)
    print(await gen.asend(None))
    print(await gen.aclose())
    try:
        await pending
    except StopAsyncIteration:
        print('exhausted')

    marker = LookupError('payload')
    gen = outcomes(marker)
    try:
        async for value in gen:
            print('yielded', value is marker)
    except LookupError as error:
        print('raised', error is marker, gen.ag_running, gen.ag_suspended)
    print(await anext(gen, 'exhausted'))

    other = Alternate()
    print(await other.__anext__(), await send_value(other), await other.aclose())


asyncio.run(main())
