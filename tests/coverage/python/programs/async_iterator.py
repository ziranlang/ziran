# Covers: builtin.aiter builtin.anext
import asyncio
class Items:
    def __aiter__(self):
        self.index = 0
        return self
    async def __anext__(self):
        self.index += 1
        if self.index > 2:
            raise StopAsyncIteration
        return self.index
async def main():
    items = aiter(Items())
    print(await anext(items), await anext(items), await anext(items, 'done'))
    try:
        await anext(items)
    except StopAsyncIteration:
        print('exhausted')
asyncio.run(main())
