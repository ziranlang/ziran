# Covers: stdlib.asyncio.Future stdlib.asyncio.ensure_future stdlib.asyncio.isfuture
# Calls: stdlib.asyncio.Future.add_done_callback stdlib.asyncio.Future.cancel stdlib.asyncio.Future.cancelled stdlib.asyncio.Future.done stdlib.asyncio.Future.exception stdlib.asyncio.Future.get_loop stdlib.asyncio.Future.remove_done_callback stdlib.asyncio.Future.result stdlib.asyncio.Future.set_exception stdlib.asyncio.Future.set_result
import asyncio


async def main():
    seen = []

    def record(future):
        seen.append(future.result())

    loop = asyncio.get_running_loop()
    pending = loop.create_future()
    print(type(pending) is asyncio.Future, asyncio.isfuture(pending), asyncio.ensure_future(pending, loop=loop) is pending)
    pending.set_result('from loop')
    print(await pending)
    future = asyncio.Future(loop=loop)
    print(type(future) is asyncio.Future, future.get_loop() is asyncio.get_running_loop())
    print(asyncio.isfuture(future), asyncio.isfuture(None), asyncio.isfuture(1))
    print(future.done(), future.cancelled(), asyncio.ensure_future(future) is future)
    future.add_done_callback(record)
    future.add_done_callback(record)
    print(future.remove_done_callback(record), future.remove_done_callback(record))
    future.add_done_callback(record)
    try:
        future.result()
    except asyncio.InvalidStateError as error:
        print(str(error))
    print(future.set_result(15), future.done(), future.cancel(), future.exception())
    print(await future, future.result())
    await asyncio.sleep(0)
    print(seen)
    failed = asyncio.Future()
    failure = ValueError('sample')
    failed.set_exception(failure)
    print(failed.exception() is failure)
    try:
        await failed
    except ValueError as error:
        print(error is failure, str(error))
    try:
        failed.set_result(4)
    except asyncio.InvalidStateError as error:
        print(str(error))
    cancelled = asyncio.Future()
    print(cancelled.cancel('discard'), cancelled.cancelled(), cancelled.done())
    try:
        await cancelled
    except asyncio.CancelledError as error:
        print(error.args)
    for problem in (LookupError, StopIteration('stopped')):
        broken = asyncio.Future()
        broken.set_exception(problem)
        cause = broken.exception()
        print(type(cause).__name__, str(cause), cause.__cause__ is problem)
    for value in ('wrong', 2, None):
        try:
            asyncio.Future().set_exception(value)
        except TypeError as error:
            print(str(error))


asyncio.run(main())
