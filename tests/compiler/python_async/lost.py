"""Errors of tasks that nobody asks for, and of tasks that somebody does."""
import asyncio


async def bad(text):
    await asyncio.sleep(0)
    raise ValueError(text)


async def main():
    lost = asyncio.create_task(bad("lost"), name="first")
    awaited = asyncio.create_task(bad("awaited"))
    asked = asyncio.create_task(bad("asked"))
    ended = asyncio.create_task(bad("result"))
    stopped = asyncio.create_task(asyncio.sleep(9))
    second = asyncio.create_task(bad("second"), name="other")
    seen = await asyncio.gather(bad("a"), bad("b"), return_exceptions=True)
    print([str(error) for error in seen])
    try:
        await asyncio.gather(bad("c"), bad("d"))
    except ValueError as error:
        print(error)
    try:
        await awaited
    except ValueError as error:
        print(error)
    print(asked.exception())
    try:
        ended.result()
    except ValueError as error:
        print(error)
    stopped.cancel()
    await asyncio.sleep(0.01)
    print(lost.done(), second.done())


asyncio.run(main())
print("after")
