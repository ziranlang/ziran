import asyncio


async def add(a, b):
    return a + b


async def fail():
    raise ValueError("bad")


async def main():
    print("start", await add(1, 2))
    try:
        await fail()
    except ValueError as error:
        print("caught", error)


asyncio.run(main())
print("after")
