# Covers: stdlib.asyncio.StreamReaderProtocol stdlib.asyncio.StreamReader stdlib.asyncio.StreamWriter
# Calls: stdlib.asyncio.StreamReaderProtocol.connection_made stdlib.asyncio.StreamReaderProtocol.data_received stdlib.asyncio.StreamReaderProtocol.eof_received stdlib.asyncio.StreamReaderProtocol.pause_writing stdlib.asyncio.StreamReaderProtocol.resume_writing stdlib.asyncio.StreamReaderProtocol.connection_lost stdlib.asyncio.StreamWriter.write stdlib.asyncio.StreamWriter.writelines stdlib.asyncio.StreamWriter.get_extra_info stdlib.asyncio.StreamWriter.is_closing stdlib.asyncio.StreamWriter.can_write_eof stdlib.asyncio.StreamWriter.write_eof stdlib.asyncio.StreamWriter.drain stdlib.asyncio.StreamWriter.close stdlib.asyncio.StreamWriter.wait_closed
import asyncio


class Pipe:
    def __init__(self, receiver):
        self.receiver = receiver
        self.closed = False

    def write(self, data):
        receiver = self.receiver
        receiver.data_received(data)

    def writelines(self, chunks):
        for data in chunks:
            self.write(data)

    def get_extra_info(self, name, default=None):
        return 'pipe' if name == 'peername' else default

    def is_closing(self):
        return self.closed

    def can_write_eof(self):
        return True

    def write_eof(self):
        receiver = self.receiver
        print('half-close', receiver.eof_received())

    def close(self):
        self.closed = True
        receiver = self.receiver
        receiver.connection_lost(None)


async def main():
    connected = []
    reader = asyncio.StreamReader()
    protocol = asyncio.StreamReaderProtocol(reader, lambda r, w: connected.append(w))
    pipe = Pipe(protocol)
    protocol.connection_made(pipe)
    writer = connected[0]
    print(isinstance(writer, asyncio.StreamWriter), writer.get_extra_info('peername'))
    print(writer.get_extra_info('missing', 'unknown'), writer.is_closing(), writer.can_write_eof())
    writer.write(b'ab')
    protocol.pause_writing()
    waiting = asyncio.create_task(writer.drain())
    await asyncio.sleep(0)
    print(waiting.done(), await reader.readexactly(2))
    protocol.resume_writing()
    print(await waiting)
    writer.writelines([b'c', b'd\n'])
    writer.write_eof()
    print(await reader.readline(), reader.at_eof())
    writer.close()
    print(writer.is_closing(), await writer.wait_closed())


asyncio.run(main())
