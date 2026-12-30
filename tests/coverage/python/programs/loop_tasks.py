# Covers: stdlib.asyncio.EventLoop stdlib.asyncio.SelectorEventLoop stdlib.asyncio.BaseEventLoop stdlib.asyncio.Task
# Calls: stdlib.asyncio.EventLoop.create_task stdlib.asyncio.SelectorEventLoop.create_task stdlib.asyncio.BaseEventLoop.create_task
import asyncio
import contextvars


label = contextvars.ContextVar('label', default='root')


async def work(loop, events):
    task = asyncio.current_task()
    events.append((label.get(), task.get_name(), asyncio.get_running_loop() is loop))
    await asyncio.sleep(0)
    events.append((label.get(), task is asyncio.current_task()))
    return 42


async def fail():
    await asyncio.sleep(0)
    raise ValueError('failed')


async def nested(loop):
    future = loop.create_future()
    loop.call_soon(future.set_result, 5)
    print('future', await future, await future)
    child = asyncio.create_task(asyncio.sleep(0.001, result=9), name='timer')
    print('pending', child in asyncio.all_tasks(), len(asyncio.all_tasks(loop)))
    print('child', await child, len(asyncio.all_tasks()))
    child = loop.create_task(asyncio.sleep(60))
    await asyncio.sleep(0)
    print('cancel', child.cancel('stop'))
    try:
        await child
    except asyncio.CancelledError as exc:
        print('stopped', str(exc), child.cancelled())
    return 7


def exercise(loop):
    events = []
    context = contextvars.copy_context()
    context.run(label.set, 'child')

    def factory(owner, coro, **kwargs):
        print('factory', owner is loop, sorted(kwargs))
        return asyncio.Task(coro, loop=owner, **kwargs)

    loop.set_task_factory(factory)
    coro = work(loop, events)
    task = loop.create_task(coro, context=context, name='job')
    print(isinstance(task, asyncio.Task), task.get_loop() is loop,
          task.get_coro() is coro, task.get_context() is context, task.done())
    loop.call_soon(events.append, 'callback')
    task.add_done_callback(lambda item: events.append((item.result(), label.get())))
    print(loop.run_until_complete(task), events, task.cancel())
    task = loop.create_task(fail(), name='failure')
    loop.set_task_factory(None)
    try:
        loop.run_until_complete(task)
    except ValueError as exc:
        print(task.exception() is exc, str(exc))
    task = loop.create_task(work(loop, events))
    print(task.cancel('before start'), task.cancelling(), task.done())
    try:
        loop.run_until_complete(task)
    except asyncio.CancelledError as exc:
        print(str(exc), task.cancelled(), task.done())
    print(loop.run_until_complete(nested(loop)), len(asyncio.all_tasks(loop)))
    try:
        loop.create_task(12)
    except TypeError as exc:
        print(str(exc))


public = asyncio.EventLoop()
selector = asyncio.SelectorEventLoop()
base = asyncio.BaseEventLoop()
try:
    exercise(public)
    exercise(selector)
    try:
        base.create_task(42)
    except TypeError as exc:
        print(str(exc))
finally:
    public.close()
    selector.close()
    base.close()
try:
    public.create_task(None)
except RuntimeError as exc:
    print(str(exc))


async def implicit():
    events = []
    loop = asyncio.get_running_loop()
    task = asyncio.Task(work(loop, events), name='inside')
    print(task.get_loop() is loop, await task, events)
    peer = asyncio.create_task(asyncio.sleep(0, result=8))
    print(isinstance(peer, asyncio.Task), isinstance(asyncio.current_task(), asyncio.Task), await peer)


asyncio.run(implicit())
