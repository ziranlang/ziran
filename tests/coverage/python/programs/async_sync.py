# Covers: stdlib.asyncio.Event stdlib.asyncio.Lock stdlib.asyncio.TaskGroup stdlib.asyncio.Timeout stdlib.asyncio.gather stdlib.asyncio.sleep stdlib.asyncio.timeout stdlib.asyncio.wait_for
# Calls: stdlib.asyncio.Event.clear stdlib.asyncio.Event.is_set stdlib.asyncio.Event.set stdlib.asyncio.Event.wait stdlib.asyncio.Lock.acquire stdlib.asyncio.Lock.locked stdlib.asyncio.Lock.release stdlib.asyncio.Task.result stdlib.asyncio.TaskGroup.create_task stdlib.asyncio.Timeout.expired stdlib.asyncio.Timeout.reschedule stdlib.asyncio.Timeout.when
import asyncio


async def worker(lock, signal, index):
    await signal.wait()
    async with lock:
        print('enter', index, lock.locked())
        await asyncio.sleep(0)
        print('leave', index)
    return index * 3


async def main():
    lock = asyncio.Lock()
    signal = asyncio.Event()
    print(await lock.acquire(), lock.locked(), signal.is_set())
    async with asyncio.TaskGroup() as group:
        first = group.create_task(worker(lock, signal, 1))
        second = group.create_task(worker(lock, signal, 2))
        await asyncio.sleep(0)
        signal.set()
        signal.clear()
        lock.release()
    print(first.result(), second.result(), lock.locked(), signal.is_set())
    async with asyncio.timeout(None) as guard:
        guard.reschedule(None)
        print(guard.expired(), guard.when())
        print(await asyncio.wait_for(asyncio.sleep(0, 33), None))
    timer = asyncio.Timeout(None)
    try:
        timer.reschedule(None)
    except RuntimeError as error:
        print(str(error))
    print(await asyncio.gather(worker_ready(), worker_ready()))


async def worker_ready():
    return await asyncio.sleep(0, 'ready')


asyncio.run(main())
