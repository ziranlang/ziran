# Covers: stdlib.asyncio.create_eager_task_factory stdlib.asyncio.eager_task_factory stdlib.asyncio.wrap_future stdlib.asyncio.SelectorEventLoop
# Calls: stdlib.asyncio.SelectorEventLoop.set_task_factory stdlib.asyncio.SelectorEventLoop.run_until_complete
import asyncio
import concurrent.futures
import contextvars


label = contextvars.ContextVar('label', default='outside')


async def value():
    return label.get()


def constructor(coro, *, loop, name, context, eager_start):
    print(loop.is_running(), name, context.get(label), eager_start)
    return asyncio.Task(coro, loop=loop, name=name, context=context, eager_start=eager_start)


async def main(loop):
    loop.set_task_factory(asyncio.eager_task_factory)
    child = asyncio.create_task(value())
    print(child.done(), child.result(), child.get_name().startswith('Task-'))
    loop.set_task_factory(asyncio.create_eager_task_factory(constructor))
    context = contextvars.copy_context()
    context.run(label.set, 'inside')
    child = loop.create_task(value(), name='named', context=context)
    print(child.done(), child.get_name(), await child, label.get())
    loop.set_task_factory(None)
    source = concurrent.futures.Future()
    target = asyncio.wrap_future(source)
    print(asyncio.wrap_future(target) is target, target.get_loop() is loop)
    source.set_result(31)
    print(target.done(), await target)
    try:
        asyncio.wrap_future(42)
    except AssertionError as error:
        print(str(error))


loop = asyncio.SelectorEventLoop()
try:
    loop.run_until_complete(main(loop))
finally:
    loop.close()
