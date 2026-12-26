# Covers: stdlib.collections.abc.AsyncGenerator.aclose stdlib.collections.abc.AsyncGenerator.asend stdlib.collections.abc.AsyncGenerator.athrow
import asyncio
from collections import abc


class Channel:
    def __init__(self, ignore=False):
        self.ignore = ignore

    async def athrow(self, kind):
        print(kind.__name__)
        if not self.ignore:
            raise kind


async def run():
    stream = Channel()
    try:
        await abc.AsyncGenerator.asend(stream, 1)
    except StopAsyncIteration as end:
        print(end.args)
    try:
        await abc.AsyncGenerator.athrow(stream, ValueError('injected'))
    except ValueError as error:
        print(str(error))
    print(await abc.AsyncGenerator.aclose(stream))
    try:
        await abc.AsyncGenerator.aclose(Channel(True))
    except RuntimeError as error:
        print(str(error))


asyncio.run(run())
