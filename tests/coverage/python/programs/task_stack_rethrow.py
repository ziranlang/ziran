# Covers: stdlib.asyncio.SelectorEventLoop
# Calls: stdlib.asyncio.Task.get_stack
import asyncio


async def leaf():
    raise ValueError('failure')


async def worker():
    await leaf()


async def inspect_failure(wait_first):
    task = asyncio.create_task(worker())
    if wait_first:
        while not task.done():
            await asyncio.sleep(0)
        print([frame.f_code.co_name for frame in task.get_stack()])
    for use_result in (False, True, False):
        try:
            if use_result:
                task.result()
            else:
                await task
        except ValueError as failure:
            print(failure is task.exception(), [f.f_code.co_name for f in task.get_stack()])


loop = asyncio.SelectorEventLoop()
try:
    for wait_first in (False, True):
        loop.run_until_complete(inspect_failure(wait_first))
finally:
    loop.close()
