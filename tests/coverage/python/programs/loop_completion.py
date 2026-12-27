# Covers: stdlib.asyncio.EventLoop stdlib.asyncio.SelectorEventLoop stdlib.asyncio.BaseEventLoop
# Calls: stdlib.asyncio.BaseEventLoop.run_until_complete stdlib.asyncio.EventLoop.run_until_complete stdlib.asyncio.SelectorEventLoop.run_until_complete
import asyncio


def exercise(loop, other):
    try:
        loop.run_until_complete(123)
    except TypeError as exc:
        print(str(exc))
    done = loop.create_future()
    seen = []
    done.add_done_callback(lambda item: seen.append((item is done, item.result())))
    loop.call_soon(done.set_result, 33)
    print(loop.run_until_complete(done), seen, loop.is_running())
    loop.call_soon(seen.append, 'scheduled')
    print(loop.run_until_complete(done), seen)
    failed = loop.create_future()
    loop.call_later(0, failed.set_exception, ValueError('failed'))
    try:
        loop.run_until_complete(failed)
    except ValueError as exc:
        print(str(exc), failed.done())
    task = loop.create_future()
    loop.call_soon(loop.stop)
    try:
        loop.run_until_complete(task)
    except RuntimeError as exc:
        print(str(exc), task.done())
    loop.call_soon(task.cancel)
    try:
        loop.run_until_complete(task)
    except asyncio.CancelledError:
        print(task.done(), task.cancelled())
    try:
        loop.run_until_complete(other.create_future())
    except ValueError as exc:
        print(str(exc))


public = asyncio.EventLoop()
selector = asyncio.SelectorEventLoop()
base = asyncio.BaseEventLoop()
try:
    exercise(public, selector)
    exercise(selector, public)
    try:
        base.run_until_complete(None)
    except TypeError as exc:
        print(str(exc))
    try:
        base.run_until_complete(public.create_future())
    except ValueError as exc:
        print(str(exc))
finally:
    public.close()
    selector.close()
    base.close()
for loop in (public, selector, base):
    try:
        loop.run_until_complete(None)
    except RuntimeError as exc:
        print(str(exc))
