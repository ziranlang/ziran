# Covers: stdlib.asyncio.all_tasks stdlib.asyncio.current_task stdlib.asyncio.ensure_future stdlib.asyncio.get_running_loop stdlib.asyncio.iscoroutine stdlib.asyncio.isfuture
# Calls: stdlib.asyncio.Task.get_coro stdlib.asyncio.Task.get_loop stdlib.asyncio.Task.remove_done_callback stdlib.asyncio.Task.set_result stdlib.asyncio.Task.set_exception
import asyncio


async def work():
    await asyncio.sleep(0)
    return 'done'


async def main():
    parent = asyncio.current_task()
    coroutine = work()
    print(asyncio.iscoroutine(coroutine), asyncio.iscoroutine(1))
    task = asyncio.ensure_future(coroutine)
    print(asyncio.isfuture(task), asyncio.ensure_future(task) is task)
    print(task.get_coro() is coroutine, task.get_loop() is parent.get_loop())
    print(asyncio.get_running_loop() is task.get_loop())
    print(asyncio.all_tasks() == {parent, task})
    seen = []
    cb = lambda done: seen.append(done.result())
    task.add_done_callback(cb)
    print(task.remove_done_callback(cb))
    try:
        task.set_result(4)
    except RuntimeError as error:
        print(str(error))
    try:
        task.set_exception(ValueError('task'))
    except RuntimeError as error:
        print(str(error))
    print(await task, seen, asyncio.all_tasks() == {parent})
    try:
        asyncio.ensure_future(1)
    except TypeError as error:
        print(str(error))


asyncio.run(main())
for call in (asyncio.current_task, asyncio.get_running_loop, asyncio.all_tasks):
    try:
        call()
    except RuntimeError as error:
        print(str(error))
