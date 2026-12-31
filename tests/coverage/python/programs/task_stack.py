# Covers: stdlib.asyncio.create_task
# Calls: stdlib.asyncio.Task.get_stack
import asyncio


def fail():
    raise LookupError('nested')


async def leaf():
    fail()


async def worker(raises):
    await asyncio.sleep(0)
    if raises:
        await leaf()
    return 42


async def inspect_tasks():
    for raises in (False, True):
        task = asyncio.create_task(worker(raises))
        frame = task.get_stack()[0]
        await asyncio.sleep(0)
        print(frame is task.get_stack()[0], frame.f_code.co_name)
        while not task.done():
            await asyncio.sleep(0)
        for limit in (None, -1, 0, 1, 2, 3):
            print([f.f_code.co_name for f in task.get_stack(limit=limit)])
        if raises:
            frames = task.get_stack()
            print(frames[0] is frame)
            trace = task.exception().__traceback__
            for item in frames:
                print(trace.tb_frame is item, trace.tb_lineno)
                trace = trace.tb_next
            print(trace is None)
        else:
            print(task.result())
    task = asyncio.create_task(worker(False))
    task.cancel()
    try:
        await task
    except asyncio.CancelledError:
        print(task.get_stack())


asyncio.run(inspect_tasks())
