# Covers: stdlib.asyncio.StreamReader stdlib.asyncio.IncompleteReadError stdlib.asyncio.LimitOverrunError
# Calls: stdlib.asyncio.StreamReader.at_eof stdlib.asyncio.StreamReader.exception stdlib.asyncio.StreamReader.feed_data stdlib.asyncio.StreamReader.feed_eof stdlib.asyncio.StreamReader.read stdlib.asyncio.StreamReader.readexactly stdlib.asyncio.StreamReader.readline stdlib.asyncio.StreamReader.readuntil stdlib.asyncio.StreamReader.set_exception stdlib.asyncio.StreamReader.set_transport
import asyncio


class FlowControl:
    def pause_reading(self):
        print('pause')

    def resume_reading(self):
        print('resume')


async def main():
    stream = asyncio.StreamReader(limit=4)
    stream.set_transport(FlowControl())
    print(stream.exception(), stream.at_eof(), await stream.read(0))
    stream.feed_data(b'abc\r')
    pending = asyncio.create_task(stream.readuntil((b'\r\n', b'!')))
    await asyncio.sleep(0)
    try:
        await stream.readexactly(12)
    except RuntimeError as error:
        print(str(error))
    stream.feed_data(b'\ndef!gh')
    print(await pending, await stream.readuntil((b'!', b'!!')))
    stream.feed_eof()
    print(stream.at_eof(), await stream.read(1))
    try:
        await stream.readexactly(2)
    except asyncio.IncompleteReadError as error:
        print(error.partial, error.expected, stream.at_eof())
    lines = asyncio.StreamReader(limit=3)
    lines.feed_data(b'long\nhi\nx')
    try:
        await lines.readuntil()
    except asyncio.LimitOverrunError as error:
        print(error.consumed, str(error))
    try:
        await lines.readline()
    except ValueError as error:
        print(str(error))
    lines.feed_eof()
    print(await lines.readline(), await lines.readline(), await lines.readline())
    failed = asyncio.StreamReader()
    problem = ValueError('read error')
    failed.set_exception(problem)
    try:
        await failed.read()
    except ValueError as error:
        print(failed.exception() is problem, error is problem)


asyncio.run(main())
