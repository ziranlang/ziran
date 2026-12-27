# Covers: stdlib.asyncio.BaseEventLoop stdlib.asyncio.EventLoop stdlib.asyncio.SelectorEventLoop
# Calls: stdlib.asyncio.BaseEventLoop.call_at stdlib.asyncio.BaseEventLoop.call_exception_handler stdlib.asyncio.BaseEventLoop.call_later stdlib.asyncio.BaseEventLoop.call_soon stdlib.asyncio.BaseEventLoop.close stdlib.asyncio.BaseEventLoop.create_future stdlib.asyncio.BaseEventLoop.default_exception_handler stdlib.asyncio.BaseEventLoop.get_debug stdlib.asyncio.BaseEventLoop.get_exception_handler stdlib.asyncio.BaseEventLoop.get_task_factory stdlib.asyncio.BaseEventLoop.is_closed stdlib.asyncio.BaseEventLoop.is_running stdlib.asyncio.BaseEventLoop.set_debug stdlib.asyncio.BaseEventLoop.set_exception_handler stdlib.asyncio.BaseEventLoop.set_task_factory stdlib.asyncio.BaseEventLoop.stop stdlib.asyncio.BaseEventLoop.time stdlib.asyncio.EventLoop.call_at stdlib.asyncio.EventLoop.call_exception_handler stdlib.asyncio.EventLoop.call_later stdlib.asyncio.EventLoop.call_soon stdlib.asyncio.EventLoop.close stdlib.asyncio.EventLoop.create_future stdlib.asyncio.EventLoop.default_exception_handler stdlib.asyncio.EventLoop.get_debug stdlib.asyncio.EventLoop.get_exception_handler stdlib.asyncio.EventLoop.get_task_factory stdlib.asyncio.EventLoop.is_closed stdlib.asyncio.EventLoop.is_running stdlib.asyncio.EventLoop.set_debug stdlib.asyncio.EventLoop.set_exception_handler stdlib.asyncio.EventLoop.set_task_factory stdlib.asyncio.EventLoop.stop stdlib.asyncio.EventLoop.time stdlib.asyncio.SelectorEventLoop.call_at stdlib.asyncio.SelectorEventLoop.call_exception_handler stdlib.asyncio.SelectorEventLoop.call_later stdlib.asyncio.SelectorEventLoop.call_soon stdlib.asyncio.SelectorEventLoop.close stdlib.asyncio.SelectorEventLoop.create_future stdlib.asyncio.SelectorEventLoop.default_exception_handler stdlib.asyncio.SelectorEventLoop.get_debug stdlib.asyncio.SelectorEventLoop.get_exception_handler stdlib.asyncio.SelectorEventLoop.get_task_factory stdlib.asyncio.SelectorEventLoop.is_closed stdlib.asyncio.SelectorEventLoop.is_running stdlib.asyncio.SelectorEventLoop.set_debug stdlib.asyncio.SelectorEventLoop.set_exception_handler stdlib.asyncio.SelectorEventLoop.set_task_factory stdlib.asyncio.SelectorEventLoop.stop stdlib.asyncio.SelectorEventLoop.time
import asyncio


def controls(loop):
    print(isinstance(loop, asyncio.AbstractEventLoop), loop.is_running(), loop.is_closed())
    print(loop.get_debug(), loop.get_task_factory(), loop.get_exception_handler())
    print(loop.time() > 0)
    print(loop.set_debug(True), loop.get_debug(), loop.set_debug(False))
    for setter in (loop.set_task_factory, loop.set_exception_handler):
        try:
            setter(42)
        except TypeError as e:
            print(e)

    def hook(source, context):
        print(source is loop, context['message'])

    print(loop.set_task_factory(hook), loop.get_task_factory() is hook)
    print(loop.set_task_factory(None), loop.get_task_factory())
    print(loop.set_exception_handler(hook), loop.get_exception_handler() is hook)
    print(loop.call_exception_handler({'message': 'delivered'}))
    print(loop.set_exception_handler(None), loop.get_exception_handler())
    print(loop.default_exception_handler({'message': 'manual diagnostic', 'value': 3}))
    future = loop.create_future()
    print(type(future) is asyncio.Future, future.get_loop() is loop, future.done())
    print(future.set_result(14), future.result(), future.done())
    now = loop.time()
    pending = [loop.call_at(now + 60, print, 'later'), loop.call_later(30, print, 'later'),
               loop.call_soon(print, 'soon')]
    print(pending[0].when() == now + 60, pending[1].when() > now, pending[2].cancelled())
    for handle in pending:
        handle.cancel()
        print(handle.cancelled())
    print(loop.stop(), loop.close(), loop.close(), loop.is_closed())
    try:
        loop.call_soon(print)
    except RuntimeError as e:
        print(e)


base = asyncio.BaseEventLoop()
controls(base)
selector = asyncio.SelectorEventLoop()
controls(selector)
public = asyncio.EventLoop()
controls(public)
