# Covers: stdlib.asyncio.Condition stdlib.asyncio.Lock stdlib.asyncio.CancelledError
# Calls: stdlib.asyncio.Condition.notify stdlib.asyncio.Condition.notify_all stdlib.asyncio.Condition.wait stdlib.asyncio.Condition.wait_for
import asyncio


async def wait_for_item(cond, items):
    async with cond:
        try:
            return await cond.wait_for(lambda: items and items[-1])
        except asyncio.CancelledError:
            print('cancelled', cond.locked())
            raise


async def main():
    lock = asyncio.Lock()
    cond = asyncio.Condition(lock)
    try:
        await cond.wait()
    except RuntimeError as error:
        print(str(error))
    try:
        cond.notify()
    except RuntimeError as error:
        print(str(error))
    items = []
    first = asyncio.create_task(wait_for_item(cond, items))
    second = asyncio.create_task(wait_for_item(cond, items))
    await asyncio.sleep(0)
    async with lock:
        print(cond.locked())
        cond.notify(1)
        first.cancel()
        items.append('ready')
    try:
        await first
    except asyncio.CancelledError:
        pass
    print(await second, cond.locked())
    async with cond:
        print(lock.locked(), await cond.wait_for(lambda: 7))
        cond.notify_all()
    print(lock.locked())


asyncio.run(main())
