import asyncio


async def step():
    print('start')
    return 1


async def main():
    await step()
    raise ValueError('after a step')


asyncio.run(main())
