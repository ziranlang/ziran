# Covers: stdlib.asyncio.StreamReader stdlib.asyncio.LimitOverrunError stdlib.asyncio.IncompleteReadError
# Calls: stdlib.asyncio.StreamReader.read stdlib.asyncio.StreamReader.readuntil stdlib.asyncio.StreamReader.readexactly
import asyncio


async def main():
    failed = asyncio.StreamReader()
    stalled = asyncio.create_task(failed.read(1))
    await asyncio.sleep(0)
    interrupted = OSError('disconnected')
    failed.set_exception(interrupted)
    try:
        await stalled
    except OSError as error:
        print(error is interrupted)
    reader = asyncio.StreamReader(3)
    for sep in ((), b'', (b'x', b'')):
        try:
            await reader.readuntil(sep)
        except ValueError as error:
            print(str(error))
    reader.feed_data(b'abcdef')
    try:
        await reader.readuntil(b'--')
    except asyncio.LimitOverrunError as error:
        print(str(error), error.consumed)
    reader.feed_eof()
    print(await reader.read(), reader.at_eof())
    stream = asyncio.StreamReader()
    pending = asyncio.create_task(stream.readexactly(4))
    await asyncio.sleep(0)
    stream.feed_data(b'xy')
    await asyncio.sleep(0)
    print(pending.done())
    stream.feed_data(b'zw12')
    print(await pending)
    stream.feed_eof()
    try:
        await stream.readuntil((b'123', b'456'))
    except asyncio.IncompleteReadError as error:
        print(error.partial, error.expected, str(error))


asyncio.run(main())
