# Covers: stdlib.concurrent stdlib.asyncio.SelectorEventLoop stdlib.asyncio.EventLoop stdlib.asyncio.BaseEventLoop
# Calls: stdlib.asyncio.SelectorEventLoop.run_in_executor stdlib.asyncio.EventLoop.run_in_executor stdlib.asyncio.BaseEventLoop.run_in_executor
import asyncio
import concurrent.futures


class Deferred(concurrent.futures.Executor):
    def __init__(self, loop):
        self.loop = loop

    def submit(self, fn, /, *args, **kwargs):
        self.source = source = concurrent.futures.Future()

        def execute():
            if source.set_running_or_notify_cancel():
                try:
                    value = fn(*args, **kwargs)
                except BaseException as error:
                    source.set_exception(error)
                else:
                    source.set_result(value)

        self.loop.call_later(0, execute)
        return source


def fail(kind):
    raise kind('executor failure')


def exercise(loop):
    with Deferred(loop) as executor:
        target = loop.run_in_executor(executor, pow, 2, 5)
        print(target.get_loop() is loop, target.done(), executor.source.done())
        print(loop.run_until_complete(target), target.done(), executor.source.result())
        target = loop.run_in_executor(executor, int, 'invalid')
        try:
            loop.run_until_complete(target)
        except ValueError as error:
            print(type(error).__name__, error is executor.source.exception())
        target = loop.run_in_executor(executor, str, 'cancelled')
        executor.source.cancel()
        try:
            loop.run_until_complete(target)
        except asyncio.CancelledError:
            print(target.cancelled(), executor.source.cancelled())
        target = loop.run_in_executor(executor, print, 'must not run')
        target.cancel()
        try:
            loop.run_until_complete(target)
        except asyncio.CancelledError:
            print('target', target.cancelled(), executor.source.cancelled())
        for kind in (concurrent.futures.CancelledError, concurrent.futures.InvalidStateError):
            target = loop.run_in_executor(executor, fail, kind)
            try:
                loop.run_until_complete(target)
            except (asyncio.CancelledError, asyncio.InvalidStateError) as error:
                print(type(error).__name__, error.args, target.cancelled())


selector = asyncio.SelectorEventLoop()
public = asyncio.EventLoop()
for loop in (selector, public):
    try:
        exercise(loop)
    finally:
        loop.close()


# The base loop accepts a submission without a selector. Its pending work
# belongs to the executor, even if the loop closes before completion.
base = asyncio.BaseEventLoop()
with Deferred(base) as executor:
    target = base.run_in_executor(executor, abs, -7)
    print(target.get_loop() is base, target.done())
    base.close()
    executor.source.cancel()
    print(executor.source.cancelled(), target.done())
    try:
        base.run_in_executor(executor, print, 'never')
    except RuntimeError as error:
        print(str(error))
