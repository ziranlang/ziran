# Covers: stdlib.asyncio.BaseEventLoop stdlib.asyncio.EventLoop
# Calls: stdlib.asyncio.BaseEventLoop.shutdown_asyncgens stdlib.asyncio.BaseEventLoop.shutdown_default_executor stdlib.asyncio.EventLoop.shutdown_asyncgens stdlib.asyncio.EventLoop.shutdown_default_executor
import asyncio


async def source():
    try:
        yield 1
    finally:
        await asyncio.sleep(0)
        print('closed')


async def begin(gen):
    print(await gen.__anext__())


def shutdown(owner):
    for timeout in (None, 0):
        print(loop.run_until_complete(owner.shutdown_asyncgens()) is None)
        print(loop.run_until_complete(owner.shutdown_default_executor(timeout=timeout)) is None)
        try:
            owner.run_in_executor(None, print)
        except RuntimeError as error:
            print(str(error))


base = asyncio.BaseEventLoop()
loop = asyncio.EventLoop()
try:
    # The base loop has no selector, so drive both shutdowns on the concrete loop.
    shutdown(base)
    gen = source()
    loop.run_until_complete(begin(gen))
    shutdown(loop)
    print(gen.ag_frame is None)
finally:
    base.close()
    loop.close()
