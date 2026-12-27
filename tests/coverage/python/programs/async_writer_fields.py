# Covers: stdlib.asyncio.StreamWriter stdlib.asyncio.StreamReaderProtocol stdlib.asyncio.StreamReader stdlib.asyncio.get_running_loop
# Reads: stdlib.asyncio.StreamWriter.transport
import asyncio


class Sink:
    def __init__(self):
        self.chunks = []
        self.closed = False

    def write(self, data):
        self.chunks.append(data)

    def close(self):
        self.closed = True

    def is_closing(self):
        return self.closed


async def main():
    loop = asyncio.get_running_loop()
    reader = asyncio.StreamReader()
    protocol = asyncio.StreamReaderProtocol(reader)
    sink = Sink()
    writer = asyncio.StreamWriter(sink, protocol, reader, loop)
    writer.write(b'data')
    print(writer.transport is sink, writer.transport.chunks)
    writer.close()
    protocol.connection_lost(None)
    print(await writer.wait_closed(), writer.transport.closed)


asyncio.run(main())
