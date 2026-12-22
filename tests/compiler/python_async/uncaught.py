import asyncio


async def later():
    await asyncio.sleep(0.01)
    print('later')
    raise ValueError('lost')


def main():
    asyncio.run(later())
    print('never')


print('before')
main()
print('never')
