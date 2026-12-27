# Covers: stdlib.asyncio.LifoQueue stdlib.asyncio.PriorityQueue stdlib.asyncio.Queue stdlib.asyncio.QueueShutDown stdlib.asyncio.create_task stdlib.asyncio.sleep
# Reads: stdlib.asyncio.LifoQueue.maxsize stdlib.asyncio.PriorityQueue.maxsize stdlib.asyncio.Queue.maxsize
import asyncio


async def main():
    for queue in (asyncio.Queue(), asyncio.LifoQueue(2), asyncio.PriorityQueue(4)):
        print(queue.maxsize, queue.empty())
        pending = [asyncio.create_task(queue.get()) for i in range(3)]
        await asyncio.sleep(0)
        queue.shutdown(immediate=True)
        for task in pending:
            try:
                await task
            except asyncio.QueueShutDown:
                print('stopped', task.done())
    queue = asyncio.PriorityQueue()
    for item in [(4, 'd'), (2, 'b'), (2, 'a')]:
        await queue.put(item)
    print(await queue.get())
    waiter = asyncio.create_task(queue.join())
    await asyncio.sleep(0)
    queue.shutdown(immediate=True)
    await asyncio.sleep(0)
    print(queue.empty(), queue.qsize(), waiter.done())
    queue.task_done()
    await waiter
    print(waiter.done())
    queue.shutdown(immediate=True)


asyncio.run(main())
