# Covers: stdlib.asyncio.create_task stdlib.asyncio.sleep
# Calls: stdlib.asyncio.Task.add_done_callback stdlib.asyncio.Task.cancel stdlib.asyncio.Task.cancelled stdlib.asyncio.Task.cancelling stdlib.asyncio.Task.done stdlib.asyncio.Task.exception stdlib.asyncio.Task.get_name stdlib.asyncio.Task.result stdlib.asyncio.Task.set_name stdlib.asyncio.Task.uncancel
import asyncio


async def work(value):
    await asyncio.sleep(0)
    return value


async def main():
    seen = []
    task = asyncio.create_task(work(6), name='first')
    print(task.done(), task.cancelled(), task.cancelling(), task.get_name())
    task.set_name('worker')
    task.add_done_callback(lambda done: seen.append(done.result()))
    try:
        task.exception()
    except asyncio.InvalidStateError as error:
        print(str(error))
    print(await task)
    await asyncio.sleep(0)
    print(task.get_name(), task.result(), task.exception(), seen, task.cancel())
    task = asyncio.create_task(work(8))
    await asyncio.sleep(0)
    print(task.cancel(), task.cancelling())
    try:
        await task
    except asyncio.CancelledError:
        print(task.done(), task.cancelled(), task.uncancel(), task.cancelling())


asyncio.run(main())
