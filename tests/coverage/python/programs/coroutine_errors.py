# Covers: AsyncFunctionDef Await
# Calls: stdlib.types.CoroutineType.send stdlib.types.CoroutineType.throw stdlib.types.CoroutineType.close
import asyncio
import warnings


async def worker(mode):
    print('entered', mode)
    try:
        value = await asyncio.sleep(0, result=41)
        return value + 1
    except GeneratorExit:
        if mode == 'ignore':
            await asyncio.sleep(0)
        if mode == 'fail':
            raise LookupError('cleanup')
        return 17
    except asyncio.CancelledError:
        return 'cancel caught'
    finally:
        print('cleanup')


def report(fn, *args):
    try:
        print('returned', fn(*args))
    except StopIteration as end:
        print('finished', end.value)
    except BaseException as error:
        print(type(error).__name__, str(error))
    print(work.cr_suspended, work.cr_frame is None)


for mode in ('success', 'cancel', 'close', 'ignore', 'fail'):
    work = worker(mode)
    print(work.send(None))
    if mode == 'success':
        report(work.send, 9)
    elif mode == 'cancel':
        report(work.throw, asyncio.CancelledError)
    else:
        report(work.close)
    report(work.close)
    report(work.send, None)
    report(work.throw, ValueError)

work = worker('never')
report(work.send, 1)
report(work.send)
report(work.close, None)
report(work.throw)
report(work.throw, 123)
report(work.throw, int)
report(work.throw, ValueError('before start'))
work = worker('closed')
report(work.close)
report(work.close)


async def reenter():
    for fn, args in ((work.send, (None,)), (work.throw, (ValueError,)), (work.close, ())):
        try:
            fn(*args)
        except ValueError as error:
            print(str(error), work.cr_running, work.cr_suspended)
    await asyncio.sleep(0)


work = reenter()
print(work.send(None))
try:
    work.throw(RuntimeError('injected'))
except RuntimeError as error:
    print(str(error))
print(work.close())


async def caught():
    try:
        await asyncio.sleep(0)
    except ValueError as error:
        print('caught', str(error))
        await asyncio.sleep(0)
        raise


work = caught()
print(work.send(None))
print(work.throw(ValueError('kept')))
report(work.send, None)

for work in (worker('invalid'), asyncio.sleep(0)):
    for fn in (work.send, work.throw, work.close):
        try:
            fn(value=None)
        except TypeError as error:
            print(str(error))
    try:
        work.throw(1, 2, 3, 4)
    except TypeError as error:
        print(str(error))
    print(work.close())


with warnings.catch_warnings(record=True) as caught_warnings:
    warnings.simplefilter('always')
    for args in ((ValueError, 'legacy'), (ValueError('old'), 'extra'),
                 (KeyError, 'key', False)):
        work = worker('never')
        report(work.throw, *args)
        work.close()
    print([str(item.message) for item in caught_warnings])
