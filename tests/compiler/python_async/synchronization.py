import asyncio
from asyncio import Semaphore


async def main():
    permit = Semaphore(0)
    pending = asyncio.create_task(permit.acquire())
    protected = asyncio.shield(pending)
    protected.cancel()
    await asyncio.sleep(0)
    print(protected.cancelled(), pending.done(), permit.locked())
    permit.release()
    print(await pending, permit.locked())
    future = asyncio.Future()
    future.set_result(42)
    print(await asyncio.shield(future))


asyncio.run(main())
