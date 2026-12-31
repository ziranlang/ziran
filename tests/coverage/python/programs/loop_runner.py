# Covers: stdlib.asyncio.Runner
# Calls: stdlib.asyncio.Runner.get_loop stdlib.asyncio.Runner.run stdlib.asyncio.Runner.close
import asyncio
import contextvars


label = contextvars.ContextVar('label', default='outer')
seen = []


async def change(value):
    previous = label.get()
    label.set(value)
    await asyncio.sleep(0)
    return previous, label.get(), asyncio.get_running_loop() is loop


async def background():
    try:
        await asyncio.sleep(60)
    finally:
        await asyncio.sleep(0)
        seen.append('closed')


async def start():
    task = asyncio.create_task(background())
    await asyncio.sleep(0)
    return task


def factory():
    seen.append('created')
    return asyncio.new_event_loop()


runner = asyncio.Runner(debug=True, loop_factory=factory)
runner.close()
print(seen)
with runner as entered:
    loop = runner.get_loop()
    print(entered is runner, seen, loop is runner.get_loop(), loop.get_debug())
    print(runner.run(change('one')), label.get())
    context = contextvars.copy_context()
    print(runner.run(change('two'), context=context), context.get(label))
    print(runner.run(change('three')), label.get())
    task = runner.run(start())
    print(task.done(), loop.is_running())
print(seen, loop.is_closed(), task.cancelled(), runner.close())
try:
    runner.get_loop()
except RuntimeError as error:
    print(str(error))

with asyncio.Runner() as other:
    loop = other.get_loop()
    print(asyncio.get_event_loop() is loop, other.run(change('again')))
    try:
        other.run(123)
    except ValueError as error:
        print(str(error))
print(loop.is_closed())
