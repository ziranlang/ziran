# Covers: AsyncFunctionDef Await AsyncFor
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


async def packets(payload):
    try:
        yield payload
        yield None
        yield False
    finally:
        await asyncio.sleep(0)
        print('packets cleaned')


async def check_packets():
    payload = asyncio.sleep(0, result=42)
    gen = packets(payload)
    first = await gen.asend(None)
    print('payload', first is payload, await first)
    async for value in gen:
        print('item', value)
    else:
        print('drained')
    async for value in gen:
        print('unexpected', value)
    else:
        print('already drained')
    try:
        await gen.__anext__()
    except StopAsyncIteration:
        print('direct end')

    payload = asyncio.sleep(0, result=17)
    gen = packets(payload)
    async for value in gen:
        print('packet', value is payload, await value)
        break
    else:
        print('unexpected exhaustion')
    print('interrupted', gen.ag_suspended, await gen.aclose())


async def drain(gen):
    async for value in gen:
        print('draining', value)


async def main():
    await check_packets()
    gen = outcomes(StopAsyncIteration('inside'))
    try:
        async for value in gen:
            print('inside', str(value))
    except RuntimeError as error:
        print(str(error), type(error.__cause__).__name__)

    gen = stream()
    work = asyncio.create_task(drain(gen))
    await asyncio.sleep(0)
    print('cancel loop', gen.ag_running, work.cancel('drain'))
    try:
        await work
    except asyncio.CancelledError as error:
        print(str(error), gen.ag_running, gen.ag_suspended)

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
