# Covers: stdlib.asyncio.Semaphore stdlib.asyncio.BoundedSemaphore stdlib.asyncio.CancelledError
# Calls: stdlib.asyncio.Semaphore.acquire stdlib.asyncio.Semaphore.locked stdlib.asyncio.Semaphore.release stdlib.asyncio.BoundedSemaphore.acquire stdlib.asyncio.BoundedSemaphore.locked stdlib.asyncio.BoundedSemaphore.release
import asyncio


async def borrow(sem, index, order):
    async with sem as token:
        order.append((index, token, sem.locked()))
        await asyncio.sleep(0)


async def exercise(sem):
    print(sem.locked(), await sem.acquire(), sem.locked())
    order = []
    tasks = [asyncio.create_task(borrow(sem, i, order)) for i in range(3)]
    await asyncio.sleep(0)
    sem.release()
    tasks[0].cancel()
    try:
        await tasks[0]
    except asyncio.CancelledError:
        print('cancelled')
    await tasks[1]
    await tasks[2]
    print(order, sem.locked())
    try:
        sem.release()
        print(await sem.acquire(), sem.locked(), await sem.acquire(), sem.locked())
    except ValueError as error:
        print(str(error))


async def main():
    try:
        asyncio.Semaphore(-1)
    except ValueError as error:
        print(str(error))
    await exercise(asyncio.Semaphore())
    await exercise(asyncio.BoundedSemaphore(value=1))


asyncio.run(main())
