# Covers: stdlib.asyncio.gather stdlib.asyncio.SelectorEventLoop stdlib.asyncio.CancelledError
# Calls: stdlib.asyncio.SelectorEventLoop.run_until_complete stdlib.asyncio.SelectorEventLoop.create_future
import asyncio


async def worker(value, seen):
    seen.append(value)
    await asyncio.sleep(0)
    return value


async def fail():
    raise ValueError('broken')


class Answer:
    def __await__(self):
        return asyncio.sleep(0, 44).__await__()


async def main(loop):
    seen = []
    child = worker(42, seen)
    print(await asyncio.gather(child, worker(43, seen), child), seen)
    print(await asyncio.gather(Answer()))
    print(await asyncio.gather())
    finished = loop.create_future()
    finished.set_result('now')
    eager = asyncio.gather(finished, finished)
    print(eager.done(), eager.result(), eager.cancel())
    pending = loop.create_future()
    failed = asyncio.gather(pending, fail())
    try:
        await failed
    except ValueError as error:
        print(str(error), failed.cancel(), pending.done())
    pending.set_result(5)
    stopped = loop.create_future()
    stopped.cancel('stop')
    results = await asyncio.gather(pending, fail(), stopped, return_exceptions=True)
    print(results[0], type(results[1]).__name__, results[1].args,
          type(results[2]).__name__, results[2].args)
    child = loop.create_task(asyncio.Event().wait())
    child.cancel('child')
    first, second = await asyncio.gather(child, child, return_exceptions=True)
    print(first.args, second.args, first is second)
    for keep in (False, True):
        waiter = asyncio.Event()
        task = loop.create_task(waiter.wait())
        group = asyncio.gather(task, waiter.wait(), return_exceptions=keep)
        await asyncio.sleep(0)
        print(group.cancel('halt'), group.done())
        try:
            await group
        except asyncio.CancelledError as error:
            print(error.args, group.cancelled(), task.cancelled())
    try:
        asyncio.gather(1)
    except TypeError as error:
        print(str(error))


loop = asyncio.SelectorEventLoop()
other = asyncio.SelectorEventLoop()
try:
    loop.run_until_complete(main(loop))
    before = loop.create_future()
    loop.call_soon(before.set_result, 7)
    print(loop.run_until_complete(asyncio.gather(before, before)))
    try:
        asyncio.gather(before, other.create_future())
    except ValueError as error:
        print(str(error))
finally:
    loop.close()
    other.close()
