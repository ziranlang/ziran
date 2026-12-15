# Covers: AsyncFunctionDef AsyncFor AsyncWith Await stdlib.asyncio builtin.StopAsyncIteration
import asyncio
class Stream:
    async def __aenter__(self):
        self.n = 0
        return self
    async def __aexit__(self, kind, value, trace):
        print('closed')
    def __aiter__(self):
        return self
    async def __anext__(self):
        self.n += 1
        if self.n > 3:
            raise StopAsyncIteration
        return self.n
async def double(x):
    return x * 2
async def main():
    async with Stream() as stream:
        async for n in stream:
            print(await double(n))
asyncio.run(main())
print('result', asyncio.run(double(7)))
