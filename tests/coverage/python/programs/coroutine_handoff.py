# Covers: stdlib.asyncio.sleep stdlib.asyncio.run
# Calls: stdlib.types.CoroutineType.send stdlib.types.CoroutineType.throw stdlib.types.CoroutineType.close
import asyncio
import sys


async def pause():
    try:
        print('start', sys._getframe() is work.cr_frame)
        first = await asyncio.sleep(0, result=20)
        print('resume', sys._getframe() is work.cr_frame)
        return first + await asyncio.sleep(0, result=22)
    finally:
        print('clean')


async def cancel():
    task = asyncio.create_task(work)
    await asyncio.sleep(0)
    print('cancel', task.cancel())
    try:
        await task
    except asyncio.CancelledError:
        print('cancelled', work.cr_frame is None)


work = pause()
print(work.send(None), work.cr_suspended)
print(asyncio.run(work), work.cr_frame is None)
work = pause()
asyncio.run(cancel())

for action in ('return', 'throw', 'close'):
    delay = asyncio.sleep(0, result=73)
    print(delay.send(None))
    try:
        if action == 'return':
            delay.send(9)
        elif action == 'throw':
            delay.throw(asyncio.CancelledError('abort'))
        else:
            print(delay.close())
    except StopIteration as end:
        print(end.value)
    except asyncio.CancelledError as error:
        print(str(error))
    print(delay.close())
    try:
        delay.send(None)
    except RuntimeError as error:
        print(str(error))


async def fail():
    raise StopIteration(5)


for work in (fail(), asyncio.sleep(1), asyncio.sleep('bad')):
    try:
        work.send(None)
    except (RuntimeError, TypeError) as error:
        print(str(error), str(error.__cause__))
    print(work.close())


async def timers():
    for action in ('close', 'throw'):
        delay = asyncio.sleep(60)
        future = delay.send(None)
        print('waiting', future.done())
        try:
            if action == 'throw':
                delay.throw(asyncio.CancelledError())
            else:
                delay.close()
        except asyncio.CancelledError:
            print('interrupted')
        print('released', future.done(), future.cancelled())
        future.cancel()


asyncio.run(timers())
