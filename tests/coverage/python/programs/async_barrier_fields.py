# Covers: stdlib.asyncio.Barrier stdlib.asyncio.CancelledError
# Reads: stdlib.asyncio.Barrier.broken stdlib.asyncio.Barrier.n_waiting stdlib.asyncio.Barrier.parties
import asyncio


async def main():
    barrier = asyncio.Barrier(parties=3)
    print(barrier.parties, barrier.n_waiting, barrier.broken)
    task = asyncio.create_task(barrier.wait())
    await asyncio.sleep(0)
    print(barrier.n_waiting)
    task.cancel()
    try:
        await task
    except asyncio.CancelledError:
        print(barrier.n_waiting, barrier.broken)
    await barrier.abort()
    print(barrier.broken)
    await barrier.reset()
    print(barrier.n_waiting, barrier.broken)


asyncio.run(main())
