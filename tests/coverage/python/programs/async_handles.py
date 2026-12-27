# Covers: stdlib.asyncio.Handle stdlib.asyncio.TimerHandle stdlib.asyncio.run stdlib.asyncio.get_running_loop
# Calls: stdlib.asyncio.Handle.cancel stdlib.asyncio.Handle.cancelled stdlib.asyncio.Handle.get_context stdlib.asyncio.TimerHandle.cancel stdlib.asyncio.TimerHandle.cancelled stdlib.asyncio.TimerHandle.get_context stdlib.asyncio.TimerHandle.when
import asyncio
import contextvars


async def main():
    loop = asyncio.get_running_loop()
    var = contextvars.ContextVar('label')
    var.set('captured')
    seen = []

    def note(value):
        seen.append((value, var.get()))

    explicit = contextvars.copy_context()
    handle = asyncio.Handle(note, ('direct',), loop)
    timer = asyncio.TimerHandle(15.25, note, ('timer',), loop, context=explicit)
    var.set('current')
    print(handle.get_context().get(var), timer.get_context() is explicit)
    print(handle.cancelled(), timer.cancelled(), timer.when())
    print(timer > asyncio.TimerHandle(10, note, (), loop))
    print(handle.cancel(), handle.cancel(), handle.cancelled())
    print(timer.cancel(), timer.cancel(), timer.cancelled(), timer.when())
    first = loop.call_soon(note, 'one')
    drop = loop.call_later(60, note, 'cancelled')
    drop.cancel()
    second = loop.call_at(loop.time(), note, 'two', context=explicit)
    var.set('later')
    await asyncio.sleep(0.01)
    print(isinstance(first, asyncio.Handle), isinstance(second, asyncio.TimerHandle))
    print(seen, var.get())


asyncio.run(main())
