# Covers: stdlib.asyncio.create_task stdlib.asyncio.run stdlib.contextvars.ContextVar
import asyncio
from contextvars import ContextVar

label = ContextVar('label')


async def worker(name):
    before = label.get()
    label.set(name)
    await asyncio.sleep(0)
    return before, label.get()


async def main():
    label.set('one')
    a = asyncio.create_task(worker('a'))
    label.set('two')
    b = asyncio.create_task(worker('b'))
    print(await a, await b, label.get())


label.set('root')
asyncio.run(main())
print(label.get())
