# Covers: stdlib.asyncio.SelectorEventLoop stdlib.asyncio.TaskGroup stdlib.asyncio.timeout stdlib.asyncio.wait_for stdlib.asyncio.shield stdlib.asyncio.as_completed
# Calls: stdlib.asyncio.SelectorEventLoop.run_until_complete stdlib.asyncio.TaskGroup.create_task stdlib.asyncio.Timeout.expired stdlib.asyncio.Task.cancelling stdlib.asyncio.Task.get_loop stdlib.asyncio.Task.result
import asyncio


async def worker():
    await asyncio.sleep(0)
    return asyncio.current_task().get_name()


async def fail():
    await asyncio.sleep(0)
    raise ValueError('broken')


async def exercise(loop):
    parent = asyncio.current_task()
    async with asyncio.TaskGroup() as group:
        child = group.create_task(worker(), name='child')
    print(child.get_loop() is loop, child.result())
    try:
        async with asyncio.TaskGroup() as group:
            sibling = group.create_task(asyncio.Event().wait())
            group.create_task(fail())
    except ExceptionGroup as errors:
        print('failed', str(errors.exceptions[0]), sibling.cancelled(),
              parent.cancelling())
    try:
        async with asyncio.timeout(0) as limit:
            await asyncio.Event().wait()
    except TimeoutError:
        print('expired', limit.expired(), parent.cancelling())
    print(await asyncio.wait_for(asyncio.sleep(0, 45), 2))
    for delay in (0, 0.001):
        try:
            await asyncio.wait_for(asyncio.Event().wait(), delay)
        except TimeoutError:
            print('timed out', parent.cancelling())
    print(await asyncio.shield(asyncio.sleep(0, 46)))
    for result in asyncio.as_completed([asyncio.sleep(0, 47)], timeout=2):
        print(await result)


loop = asyncio.SelectorEventLoop()
try:
    loop.run_until_complete(exercise(loop))
finally:
    loop.close()
