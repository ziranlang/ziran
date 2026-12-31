# Covers: stdlib.asyncio.Task stdlib.asyncio.SelectorEventLoop stdlib.asyncio.current_task stdlib.asyncio.all_tasks
# Calls: stdlib.asyncio.Task.get_coro stdlib.asyncio.Task.get_context stdlib.asyncio.Task.done stdlib.asyncio.SelectorEventLoop.run_until_complete
import asyncio
import contextvars


label = contextvars.ContextVar('label', default='root')
events = []


async def immediate(value):
    task = asyncio.current_task()
    events.append((value, label.get(), task in asyncio.all_tasks()))
    label.set('nested')
    if value == 'failure':
        raise LookupError('failed')
    return 29


async def delayed():
    parent = asyncio.current_task()
    label.set('child')
    child = asyncio.Task(immediate('inner'), loop=loop, eager_start=True)
    events.append((child.done(), child.get_coro() is None, child.result(),
                   label.get(), asyncio.current_task() is parent))
    await asyncio.sleep(0)
    events.append(('resume', label.get(), asyncio.current_task() is parent))
    return 30


async def exercise():
    parent = asyncio.current_task()
    context = contextvars.copy_context()
    context.run(label.set, 'provided')
    task = asyncio.Task(immediate('first'), loop=loop, eager_start=True, context=context)
    print(task.done(), task.get_coro() is None, task.get_context() is context,
          task in asyncio.all_tasks(), task.result(), context.get(label), events)
    task.add_done_callback(lambda done: events.append(('callback', done.result())))
    failed = asyncio.Task(immediate('failure'), loop=loop, eager_start=True)
    print(failed.done(), failed.get_coro() is None, type(failed.exception()).__name__)
    coro = delayed()
    later = asyncio.Task(coro, loop=loop, eager_start=True)
    print(later.done(), later.get_coro() is coro, later in asyncio.all_tasks(),
          asyncio.current_task() is parent, label.get(), events)
    print(await later, later.get_coro() is coro, events)
    blocked = asyncio.Task(asyncio.Event().wait(), loop=loop, eager_start=True)
    print(blocked.cancel('stop'))
    try:
        await blocked
    except asyncio.CancelledError as error:
        print(blocked.cancelled(), error.args, asyncio.current_task() is parent)


loop = asyncio.SelectorEventLoop()
try:
    entry = asyncio.Task(exercise(), loop=loop, eager_start=True)
    print('idle', entry.done(), events)
    loop.run_until_complete(entry)
finally:
    loop.close()
