"""Round trips through a suspended async generator with periodic recovery."""
import asyncio


async def counter(cleanup):
    total = 0
    try:
        while True:
            try:
                delta = yield total
            except KeyError:
                delta = -1
            total += delta
    finally:
        await asyncio.sleep(0)
        cleanup.append(total)


async def main(rounds):
    cleanup = []
    gen = counter(cleanup)
    checksum = await gen.asend(None)
    for i in range(rounds):
        if i % 32 == 31:
            checksum += await gen.athrow(KeyError(i))
        else:
            checksum += await gen.asend(i % 7)
    await gen.aclose()
    print(checksum, cleanup)


asyncio.run(main(int(input())))
