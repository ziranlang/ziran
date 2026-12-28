# Covers: stdlib.asyncio.BaseEventLoop stdlib.asyncio.EventLoop stdlib.asyncio.SelectorEventLoop stdlib.asyncio.Protocol stdlib.os.mkfifo stdlib.os.open stdlib.os.unlink
# Calls: stdlib.asyncio.BaseEventLoop.connect_read_pipe stdlib.asyncio.BaseEventLoop.connect_write_pipe stdlib.asyncio.EventLoop.connect_read_pipe stdlib.asyncio.EventLoop.connect_write_pipe stdlib.asyncio.SelectorEventLoop.connect_read_pipe stdlib.asyncio.SelectorEventLoop.connect_write_pipe
import asyncio
import os


class Events(asyncio.Protocol):
    def __init__(self):
        self.events = []

    def connection_made(self, transport):
        self.events.append(('connected', transport.get_protocol() is self))

    def data_received(self, data):
        self.events.append(data)

    def pause_writing(self):
        self.events.append('pause')

    def resume_writing(self):
        self.events.append('resume')

    def eof_received(self):
        self.events.append('eof')

    def connection_lost(self, exc):
        self.events.append(('lost', exc is None))


def dispatch(loop):
    loop.call_soon(lambda: None)
    loop._run_once()


async def exercise(loop):
    os.mkfifo('channel')
    r = os.open('channel', os.O_RDONLY | os.O_NONBLOCK)
    w = os.open('channel', os.O_WRONLY | os.O_NONBLOCK)
    os.unlink('channel')
    with os.fdopen(r, 'rb', buffering=0) as source, os.fdopen(w, 'wb', buffering=0) as sink:
        if type(loop) is asyncio.BaseEventLoop:
            for operation in (loop.connect_read_pipe(Events, source), loop.connect_write_pipe(Events, sink)):
                try:
                    await operation
                except NotImplementedError as err:
                    print(type(err).__name__, source.closed, sink.closed)
            return
        # Drive this selector one batch at a time. The outer loop resumes
        # the coroutine when the transport has called connection_made.
        outer = asyncio.get_running_loop()
        loop.create_future = outer.create_future
        outer.call_soon(dispatch, loop)
        reader, readlog = await loop.connect_read_pipe(Events, source)
        outer.call_soon(dispatch, loop)
        writer, writelog = await loop.connect_write_pipe(Events, sink)
        print(readlog.events, writelog.events, reader.is_reading(), writer.can_write_eof())
        print(reader.get_extra_info('pipe') is source, writer.get_extra_info('pipe') is sink,
              os.get_blocking(r), os.get_blocking(w))
        print(writer.get_write_buffer_limits(), writer.get_write_buffer_size())
        writer.set_write_buffer_limits(low=3)
        print(writer.get_write_buffer_limits())
        try:
            writer.set_write_buffer_limits(high=2, low=3)
        except ValueError as err:
            print(str(err))
        reader.pause_reading()
        reader.pause_reading()
        writer.writelines((b'one', bytearray(b'\0two')))
        dispatch(loop)
        print(reader.is_reading(), readlog.events)
        reader.resume_reading()
        reader.resume_reading()
        dispatch(loop)
        print(reader.is_reading(), readlog.events)
        reader.pause_reading()
        # The pipe capacity varies by kernel. Saturate it before asking the
        # transport to retain a mutable buffer, then drain just the padding.
        padding = 0
        try:
            while True:
                padding += os.write(w, b'x' * 4096)
        except BlockingIOError:
            pass
        data = bytearray(b'queued packet')
        writer.write(data)
        data[0] = 88
        print(writer.get_write_buffer_size(), writelog.events)
        while padding:
            padding -= len(os.read(r, min(4096, padding)))
        dispatch(loop)
        print(writer.get_write_buffer_size(), writelog.events, os.read(r, 13))
        reader.resume_reading()
        other = Events()
        reader.set_protocol(other)
        writer.write(memoryview(b'three'))
        writer.write_eof()
        writer.close()
        print(writer.is_closing(), sink.closed)
        for i in range(4):
            dispatch(loop)
        print(writelog.events, other.events, source.closed, sink.closed)
        print(reader.is_closing(), reader.is_reading(), loop.remove_reader(r), loop.remove_writer(w))
        reader.close()
    with open('regular', 'w+b') as file:
        for operation in (loop.connect_read_pipe(Events, file), loop.connect_write_pipe(Events, file)):
            try:
                await operation
            except ValueError as err:
                print(str(err), file.closed)


async def main():
    base = asyncio.BaseEventLoop()
    public = asyncio.EventLoop()
    selector = asyncio.SelectorEventLoop()
    for loop in (base, public, selector):
        try:
            await exercise(loop)
        finally:
            loop.close()


asyncio.run(main())
