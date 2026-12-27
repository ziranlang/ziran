# Covers: stdlib.asyncio.timeout_at stdlib.asyncio.timeout stdlib.asyncio.get_running_loop stdlib.asyncio.run
import asyncio
from time import monotonic


async def main():
    loop = asyncio.get_running_loop()
    print(abs(loop.time() - monotonic()) < 1)
    async with asyncio.timeout_at(None) as empty:
        print(empty.when(), empty.expired())
        empty.reschedule(loop.time() + 30)
        print(empty.when() > loop.time())
    deadline = loop.time() + 60
    async with asyncio.timeout_at(deadline) as future:
        print(future.when() == deadline, future.expired())
    async with asyncio.timeout(5) as relative:
        print(0 < relative.when() - loop.time() <= 5)
    try:
        async with asyncio.timeout_at(loop.time() - 1) as late:
            await asyncio.sleep(1)
    except TimeoutError:
        print(late.expired())


asyncio.run(main())
