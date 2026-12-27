# Covers: stdlib.asyncio.run stdlib.asyncio.create_task stdlib.asyncio.current_task stdlib.contextvars.ContextVar stdlib.contextvars.copy_context
# Calls: stdlib.asyncio.Task.get_context
import asyncio
from contextvars import ContextVar, copy_context

label = ContextVar('label', default='unset')


async def worker(value):
    task = asyncio.current_task()
    initial = label.get()
    label.set(value)
    await asyncio.sleep(0)
    context = task.get_context()
    return initial, label.get(), context[label], task.get_context() is context


async def main():
    print(label.get())
    label.set('first')
    left = asyncio.create_task(worker('left'))
    label.set('second')
    right = asyncio.create_task(worker('right'))
    left_context = left.get_context()
    print(left_context is right.get_context(), left_context[label], right.get_context()[label])
    label.set('parent')
    print(await left, await right)
    print(left.get_context() is left_context, left_context[label], label.get())
    context = copy_context()
    context.run(label.set, 'explicit')
    child = asyncio.create_task(worker('changed'), context=context)
    print(child.get_context() is context, await child, context[label], label.get())
    async with asyncio.TaskGroup() as group:
        member = group.create_task(worker('group'), context=context)
    print(member.result(), member.get_context() is context, label.get())


label.set('caller')
asyncio.run(main())
print(label.get())


async def callbacks():
    seen = []

    def record(future):
        seen.append((future.result(), label.get(), asyncio.current_task() is None))

    label.set('saved')
    context = copy_context()
    future = asyncio.Future()
    label.set('before')
    future.add_done_callback(record)
    future.add_done_callback(record, context=context)
    label.set('resolve')
    future.set_result(5)
    label.set('after')
    future.add_done_callback(record)
    label.set('done')
    await asyncio.sleep(0)
    print(seen, label.get())


asyncio.run(callbacks())
