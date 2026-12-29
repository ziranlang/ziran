"""Consume an async source that pauses between batches and cleans up on exhaustion."""
import asyncio


async def stream(count, cleanup):
    delivered = 0
    try:
        for index in range(count):
            if index % 64 == 0:
                await asyncio.sleep(0)
            delivered += 1
            yield index
    finally:
        await asyncio.sleep(0)
        cleanup.append(delivered)


async def main(count):
    cleanup = []
    total = 0
    async for item in stream(count, cleanup):
        total += item
    print(total, cleanup)


asyncio.run(main(int(input())))
