import asyncio


async def main():
    print([await number(1), await number(2)])


async def number(value):
    return value


asyncio.run(main())
