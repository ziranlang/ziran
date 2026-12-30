# Covers: stdlib.types.AsyncGeneratorType stdlib.types.FrameType
# Reads: stdlib.types.AsyncGeneratorType.ag_code stdlib.types.AsyncGeneratorType.ag_frame stdlib.types.AsyncGeneratorType.ag_await
import asyncio
import types


async def stream(child):
    yield 'ready'
    yield await child


async def advance(gen):
    return await gen.asend(None)


def show(gen, frame):
    print(type(gen) is types.AsyncGeneratorType, gen.ag_code is stream.__code__,
          gen.ag_frame is frame, gen.ag_frame is None, gen.ag_await is None)
    if gen.ag_frame is not None:
        print(type(frame) is types.FrameType, frame.f_code is gen.ag_code,
              frame.f_lineno, frame.f_back is None)


async def main():
    child = asyncio.sleep(0, result=42)
    gen = stream(child)
    other = stream(None)
    frame = gen.ag_frame
    print(gen.ag_code is other.ag_code, frame is other.ag_frame)
    show(gen, frame)
    await other.aclose()
    show(other, frame)
    print(await gen.asend(None))
    show(gen, frame)
    task = asyncio.create_task(advance(gen))
    await asyncio.sleep(0)
    show(gen, frame)
    print(gen.ag_await is child)
    print(await task)
    show(gen, frame)
    try:
        await gen.asend(None)
    except StopAsyncIteration:
        show(gen, frame)

    child = asyncio.sleep(30)
    gen = stream(child)
    frame = gen.ag_frame
    print(await gen.asend(None))
    task = asyncio.create_task(advance(gen))
    await asyncio.sleep(0)
    print(gen.ag_await is child, task.cancel())
    try:
        await task
    except asyncio.CancelledError:
        show(gen, frame)


asyncio.run(main())
