# Covers: stdlib.asyncio.EventLoop
import asyncio


async def nothing():
    return None


async def stream():
    yield 1
    yield 2


async def begin(gen):
    print(await nothing() is None)
    print(await gen.__anext__())


async def shutdown(loop):
    print(await loop.shutdown_asyncgens() is None)
    print(await loop.shutdown_default_executor() is None)


for method in ('__anext__', 'asend', 'athrow', 'aclose', '__aiter__'):
    loop = asyncio.EventLoop()
    gen = stream()
    try:
        # Create a request outside the loop without advancing the generator.
        if method == 'asend':
            request = gen.asend(None)
        elif method == 'athrow':
            request = gen.athrow(ValueError())
        else:
            request = getattr(gen, method)()
        loop.run_until_complete(begin(gen))
        loop.run_until_complete(shutdown(loop))
        print(method, gen.ag_frame is None)
    finally:
        loop.run_until_complete(gen.aclose())
        if method != "__aiter__":
            try:
                loop.run_until_complete(request)
            except StopAsyncIteration:
                pass
        loop.close()
