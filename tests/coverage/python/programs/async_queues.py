# Covers: stdlib.asyncio.LifoQueue stdlib.asyncio.PriorityQueue stdlib.asyncio.Queue stdlib.asyncio.QueueEmpty stdlib.asyncio.QueueFull stdlib.asyncio.QueueShutDown stdlib.asyncio.create_task stdlib.asyncio.sleep
# Calls: stdlib.asyncio.LifoQueue.empty stdlib.asyncio.LifoQueue.full stdlib.asyncio.LifoQueue.get stdlib.asyncio.LifoQueue.get_nowait stdlib.asyncio.LifoQueue.join stdlib.asyncio.LifoQueue.put stdlib.asyncio.LifoQueue.put_nowait stdlib.asyncio.LifoQueue.qsize stdlib.asyncio.LifoQueue.shutdown stdlib.asyncio.LifoQueue.task_done stdlib.asyncio.PriorityQueue.empty stdlib.asyncio.PriorityQueue.full stdlib.asyncio.PriorityQueue.get stdlib.asyncio.PriorityQueue.get_nowait stdlib.asyncio.PriorityQueue.join stdlib.asyncio.PriorityQueue.put stdlib.asyncio.PriorityQueue.put_nowait stdlib.asyncio.PriorityQueue.qsize stdlib.asyncio.PriorityQueue.shutdown stdlib.asyncio.PriorityQueue.task_done stdlib.asyncio.Queue.empty stdlib.asyncio.Queue.full stdlib.asyncio.Queue.get stdlib.asyncio.Queue.get_nowait stdlib.asyncio.Queue.join stdlib.asyncio.Queue.put stdlib.asyncio.Queue.put_nowait stdlib.asyncio.Queue.qsize stdlib.asyncio.Queue.shutdown stdlib.asyncio.Queue.task_done stdlib.asyncio.Task.done
import asyncio


async def exercise(queue):
    print(queue.empty(), queue.qsize(), queue.full())
    try:
        queue.get_nowait()
    except asyncio.QueueEmpty as error:
        print(type(error).__name__)
    queue.put_nowait(3)
    await queue.put(1)
    queue.put_nowait(2)
    print(queue.qsize(), queue.full())
    try:
        queue.put_nowait(0)
    except asyncio.QueueFull as error:
        print(type(error).__name__)
    blocked = asyncio.create_task(queue.put(4))
    await asyncio.sleep(0)
    print(blocked.done())
    queue.shutdown()
    try:
        await blocked
    except asyncio.QueueShutDown as error:
        print(type(error).__name__)
    print(queue.get_nowait(), await queue.get(), queue.get_nowait())
    for i in range(3):
        queue.task_done()
    await queue.join()
    for action in (queue.get_nowait, queue.task_done):
        try:
            action()
        except (asyncio.QueueShutDown, ValueError) as error:
            print(type(error).__name__, str(error))
    try:
        await queue.put(5)
    except asyncio.QueueShutDown as error:
        print(type(error).__name__, queue.empty())


async def main():
    await exercise(asyncio.Queue(3))
    await exercise(asyncio.LifoQueue(maxsize=3))
    await exercise(asyncio.PriorityQueue(3))


asyncio.run(main())
