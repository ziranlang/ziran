import asyncio


async def main():
    print('start')
    await asyncio.create_task(asyncio.sleep(0))
    await asyncio.Event().wait()


asyncio.run(main())
