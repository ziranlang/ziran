# Covers: AsyncFunctionDef Await
# Reads: stdlib.types.AsyncGeneratorType.ag_running stdlib.types.AsyncGeneratorType.ag_suspended
import asyncio


async def stream(mode):
    try:
        yield 'ready'
        if mode == 'wait':
            await asyncio.sleep(30)
        if mode == 'stop':
            raise StopAsyncIteration('early')
        if mode == 'sync':
            raise StopIteration('early')
    except GeneratorExit:
        print('closing')
        if mode == 'ignore':
            yield 'late'
        if mode == 'fail':
            raise LookupError('cleanup')
        raise
    finally:
        await asyncio.sleep(0)
        print('finally', mode)


def state(gen):
    print('state', gen.ag_running, gen.ag_suspended)


async def show(action):
    try:
        print('result', await action)
    except BaseException as error:
        print(type(error).__name__, str(error), type(error.__cause__).__name__)


async def main():
    async def inspect_state():
        state(active)
        await asyncio.sleep(0)
        state(active)
        yield 'first'
        state(active)

    active = inspect_state()
    pending = anext(active)
    state(active)
    print(await pending)
    await show(pending)
    print(await anext(active, 'exhausted'))
    state(active)

    for mode in ('close', 'fail', 'ignore', 'stop', 'sync', 'wait'):
        gen = stream(mode)
        state(gen)
        print(await gen.asend(None))
        state(gen)
        if mode == 'wait':
            work = asyncio.create_task(gen.__anext__())
            await asyncio.sleep(0)
            state(gen)
            await show(gen.asend(3))
            await show(gen.athrow(KeyError))
            await show(gen.aclose())
            print(work.cancel('quit'))
            await show(work)
        elif mode in ('stop', 'sync'):
            await show(gen.asend(None))
        else:
            await show(gen.aclose())
        state(gen)
        await show(gen.aclose())
        await show(gen.asend(None))
        state(gen)


asyncio.run(main())
