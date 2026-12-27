# Covers: stdlib.asyncio.Barrier stdlib.asyncio.BrokenBarrierError
# Calls: stdlib.asyncio.Barrier.abort stdlib.asyncio.Barrier.wait stdlib.asyncio.Barrier.reset
import asyncio


async def enter(barrier):
    async with barrier as position:
        return position


async def main():
    try:
        asyncio.Barrier(0)
    except ValueError as error:
        print(str(error))
    barrier = asyncio.Barrier(2)
    for i in range(2):
        first = asyncio.create_task(enter(barrier))
        await asyncio.sleep(0)
        print(await barrier.wait(), await first)
    for i in range(2):
        blocked = asyncio.create_task(barrier.wait())
        await asyncio.sleep(0)
        if i == 0:
            await barrier.reset()
        else:
            await barrier.abort()
        try:
            await blocked
        except asyncio.BrokenBarrierError as error:
            print(str(error))
    try:
        await barrier.wait()
    except asyncio.BrokenBarrierError as error:
        print(str(error))
    await barrier.reset()
    print(await asyncio.gather(enter(barrier), enter(barrier)))


asyncio.run(main())
