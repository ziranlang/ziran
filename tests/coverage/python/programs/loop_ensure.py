# Covers: stdlib.asyncio.ensure_future stdlib.asyncio.SelectorEventLoop
# Calls: stdlib.asyncio.SelectorEventLoop.run_until_complete stdlib.asyncio.SelectorEventLoop.create_future
import asyncio


class Answer:
    def __await__(self):
        return asyncio.sleep(0, 42).__await__()


async def main(loop):
    task = asyncio.ensure_future(Answer())
    print(task.get_loop() is loop, await task)
    print(await asyncio.shield(Answer()))
    print([await item for item in asyncio.as_completed([Answer()])])


loop = asyncio.SelectorEventLoop()
other = asyncio.SelectorEventLoop()
try:
    future = loop.create_future()
    print(asyncio.ensure_future(future, loop=loop) is future)
    try:
        asyncio.ensure_future(future, loop=other)
    except ValueError as error:
        print(str(error))
    print(loop.run_until_complete(Answer()))
    loop.run_until_complete(main(loop))
    asyncio.set_event_loop(loop)
    task = asyncio.ensure_future(asyncio.sleep(0, 17))
    print(task.get_loop() is loop, loop.run_until_complete(task))
finally:
    asyncio.set_event_loop(None)
    loop.close()
    other.close()


async def unused():
    return 1


coro = unused()
try:
    asyncio.ensure_future(coro, loop=loop)
except RuntimeError as error:
    print(str(error), coro.cr_frame is None)
try:
    asyncio.ensure_future(1)
except TypeError as error:
    print(str(error))
