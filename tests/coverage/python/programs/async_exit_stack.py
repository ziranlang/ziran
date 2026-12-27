# Covers: AsyncWith stdlib.contextlib stdlib.contextlib.asynccontextmanager
# Calls: stdlib.asyncio.run stdlib.contextlib.AsyncExitStack stdlib.contextlib.AsyncExitStack.aclose stdlib.contextlib.AsyncExitStack.callback stdlib.contextlib.AsyncExitStack.enter_async_context stdlib.contextlib.AsyncExitStack.enter_context stdlib.contextlib.AsyncExitStack.pop_all stdlib.contextlib.AsyncExitStack.push_async_callback stdlib.contextlib.aclosing stdlib.contextlib.nullcontext stdlib.contextlib.suppress
import asyncio
from contextlib import AsyncExitStack, aclosing, asynccontextmanager, nullcontext, suppress


@asynccontextmanager
async def session(name):
    print('begin', name)
    try:
        yield name + '!'
    except KeyError:
        print('handled')
    finally:
        print('end', name)


async def close(label):
    print('close', label)


class Service:
    async def aclose(self):
        print('closed')


async def run():
    service = Service()
    async with nullcontext(42) as value, aclosing(service) as started:
        print(started is service, value)

    async with AsyncExitStack() as stack:
        stack.callback(print, 'done')
        value = await stack.enter_async_context(session('alpha'))
        print(value)
        keep = stack.pop_all()
        stack.push_async_callback(close, 'beta')
        stack.enter_context(suppress(ValueError))
        raise ValueError('managed')
    await keep.aclose()
    async with session('recover'):
        raise KeyError('missing')


asyncio.run(run())
