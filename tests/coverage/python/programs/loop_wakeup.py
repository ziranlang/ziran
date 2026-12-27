# Covers: stdlib.asyncio.BaseEventLoop stdlib.asyncio.EventLoop stdlib.asyncio.SelectorEventLoop
# Calls: stdlib.asyncio.BaseEventLoop.call_soon_threadsafe stdlib.asyncio.EventLoop.call_soon_threadsafe stdlib.asyncio.SelectorEventLoop.call_soon_threadsafe
import asyncio
import contextvars
import selectors


def exercise(loop, selector):
    label = contextvars.ContextVar('label')
    label.set('explicit')
    context = contextvars.copy_context()
    label.set('registration')
    seen = []

    def note(value):
        seen.append((value, label.get(), asyncio.get_running_loop() is loop))

    def post():
        loop.call_soon_threadsafe(note, 'next batch')
        loop.call_soon(loop.stop)

    try:
        print(len(selector.select(0)))
        loop.call_soon(note, 'ordinary')
        handle = loop.call_soon_threadsafe(note, 'captured')
        explicit = loop.call_soon_threadsafe(note, 'supplied', context=context)
        skip = loop.call_soon_threadsafe(note, 'cancelled')
        skip.cancel()
        loop.call_soon_threadsafe(post)
        label.set('changed')
        print(handle.get_context().get(label), explicit.get_context() is context, skip.cancelled())
        ready = selector.select(0)
        print(len(ready), ready[0][1] == selectors.EVENT_READ)
        print(loop.run_forever(), seen, label.get(), len(selector.select(0)))
    finally:
        loop.close()
    try:
        loop.call_soon_threadsafe(print, 'closed')
    except RuntimeError as exc:
        print(str(exc))


first = selectors.DefaultSelector()
public = asyncio.EventLoop(first)
exercise(public, first)
second = selectors.DefaultSelector()
explicit = asyncio.SelectorEventLoop(second)
exercise(explicit, second)

# BaseEventLoop enqueues the handle before requesting a concrete wakeup.
base = asyncio.BaseEventLoop()
base.set_debug(True)
try:
    base.call_soon_threadsafe(42)
except TypeError as exc:
    print(str(exc))
try:
    base.call_soon_threadsafe(print, 'pending')
except NotImplementedError as exc:
    print(type(exc).__name__, len(base._ready))
base.close()
try:
    base.call_soon_threadsafe(print)
except RuntimeError as exc:
    print(str(exc))
