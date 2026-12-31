# Covers: stdlib.asyncio.SelectorEventLoop stdlib.asyncio.Event stdlib.asyncio.Lock stdlib.asyncio.Semaphore stdlib.asyncio.Condition stdlib.asyncio.Barrier stdlib.asyncio.Queue stdlib.asyncio.wait
# Calls: stdlib.asyncio.SelectorEventLoop.run_until_complete stdlib.asyncio.Event.wait stdlib.asyncio.Lock.acquire stdlib.asyncio.Semaphore.acquire stdlib.asyncio.Condition.wait stdlib.asyncio.Barrier.wait stdlib.asyncio.Queue.get stdlib.asyncio.Queue.put stdlib.asyncio.Queue.join
import asyncio


async def signal(condition):
    async with condition:
        condition.notify()


async def exercise(loop):
    event = asyncio.Event()
    loop.call_soon(event.set)
    print('event', await event.wait())
    lock = asyncio.Lock()
    await lock.acquire()
    loop.call_soon(lock.release)
    print('lock', await lock.acquire(), lock.locked())
    lock.release()
    permit = asyncio.Semaphore(0)
    loop.call_soon(permit.release)
    print('permit', await permit.acquire(), permit.locked())
    condition = asyncio.Condition()
    async with condition:
        sender = loop.create_task(signal(condition))
        print('condition', await condition.wait(), condition.locked())
    await sender
    barrier = asyncio.Barrier(2)
    other = loop.create_task(barrier.wait())
    print('barrier', await barrier.wait(), await other)

    queue = asyncio.Queue(1)
    first = loop.create_task(queue.get())
    second = loop.create_task(queue.get())
    loop.call_soon(first.cancel)
    loop.call_soon(queue.put_nowait, 32)
    print('queue', await second, first.cancelled())
    queue.task_done()
    queue.put_nowait(40)
    taken = []

    def consume():
        taken.append(queue.get_nowait())
        queue.task_done()

    loop.call_soon(consume)
    await queue.put(41)
    loop.call_soon(consume)
    await queue.join()
    print('joined', taken)
    pending = loop.create_future()
    done, waiting = await asyncio.wait([pending], timeout=0)
    print('timeout', len(done), pending in waiting)
    loop.call_soon(pending.set_result, 42)
    done, waiting = await asyncio.wait([pending], timeout=10)
    print('done', pending in done, len(waiting), pending.result())


loop = asyncio.SelectorEventLoop()
try:
    loop.run_until_complete(exercise(loop))
finally:
    loop.close()
