# Covers: stdlib.asyncio.BaseEventLoop stdlib.asyncio.EventLoop stdlib.asyncio.SelectorEventLoop stdlib.asyncio.Protocol stdlib.asyncio.BufferedProtocol stdlib.asyncio.Transport stdlib.socket
# Calls: stdlib.asyncio.BaseEventLoop.create_connection stdlib.asyncio.BaseEventLoop.connect_accepted_socket stdlib.asyncio.EventLoop.create_connection stdlib.asyncio.EventLoop.connect_accepted_socket stdlib.asyncio.EventLoop.create_unix_connection stdlib.asyncio.SelectorEventLoop.create_connection stdlib.asyncio.SelectorEventLoop.connect_accepted_socket stdlib.asyncio.SelectorEventLoop.create_unix_connection stdlib.asyncio.BaseEventLoop.sendfile stdlib.asyncio.EventLoop.sendfile stdlib.asyncio.SelectorEventLoop.sendfile
import asyncio
import os
import socket


class Stream(asyncio.Protocol):
    def __init__(self):
        self.events = []

    def connection_made(self, transport):
        self.events.append(('open', transport.get_protocol() is self))

    def data_received(self, data):
        self.events.append(data)

    def eof_received(self):
        self.events.append('end')
        return True

    def connection_lost(self, error):
        self.events.append(('closed', error is None))

    def pause_writing(self):
        self.events.append('pause')

    def resume_writing(self):
        self.events.append('resume')


class Buffered(asyncio.BufferedProtocol):
    def __init__(self):
        self.chunks = []
        self.buffer = bytearray(3)

    def get_buffer(self, sizehint):
        return self.buffer

    def buffer_updated(self, nbytes):
        self.chunks.append(bytes(self.buffer[:nbytes]))


def dispatch(loop):
    loop.call_soon(lambda: None)
    loop._run_once()


async def exercise(loop, base):
    left, right = socket.socketpair()
    with left, right:
        for options in ({}, {'sock': left, 'port': 1}, {'sock': left, 'ssl_handshake_timeout': 1}):
            try:
                await loop.create_connection(Stream, **options)
            except ValueError as error:
                print(str(error))
        if type(loop) is asyncio.BaseEventLoop:
            try:
                await loop.create_connection(Stream, sock=left)
            except NotImplementedError:
                print('base', left.getblocking())
            try:
                await loop.connect_accepted_socket(Stream, right)
            except NotImplementedError:
                print('accepted', right.getblocking())
            return
        outer = asyncio.get_running_loop()
        loop.create_future = outer.create_future
        outer.call_soon(dispatch, loop)
        sender, protocol = await loop.create_connection(Stream, sock=left)
        print(isinstance(sender, asyncio.Transport), protocol.events, left.getblocking())
        print(sender.get_extra_info('socket').fileno() == left.fileno(), sender.can_write_eof())
        for action in (lambda: sender.write('bad'), lambda: sender.set_write_buffer_limits(1, 2)):
            try:
                action()
            except (ValueError, TypeError) as error:
                print(str(error))
        right.setblocking(False)
        with open('stream.bin', 'rb') as source:
            for pause in (False, True):
                if pause:
                    sender.pause_reading()
                outer.call_soon(dispatch, loop)
                sent = await loop.sendfile(sender, source, 1, 4, fallback=False)
                print(sent, right.recv(4), source.tell(), sender.is_reading())
                await asyncio.sleep(0)
                sender.resume_reading()
        sender.set_write_buffer_limits(high=32, low=16)
        total = 0
        block = b'x' * 4096
        for _ in range(1024):
            sender.write(block)
            total += len(block)
            if sender.get_write_buffer_size():
                break
        else:
            raise AssertionError('stream did not block')
        # The file transfer waits for queued bytes and excludes later writes.
        print(protocol.events[-1], sender.is_closing())
        received = bytearray()
        with open('stream.bin', 'rb') as source:
            pending = asyncio.create_task(loop.sendfile(sender, source, 1, 4, fallback=False))
            await asyncio.sleep(0)
            try:
                sender.write(b'overtake')
            except RuntimeError as error:
                print(str(error), sender.is_reading())
            for _ in range(128):
                if pending.done():
                    break
                try:
                    received.extend(right.recv(65536))
                except BlockingIOError:
                    pass
                dispatch(loop)
                await asyncio.sleep(0)
            if not pending.done():
                raise AssertionError('file transfer did not finish')
            print(await pending, source.tell(), sender.is_reading())
        sender.write(b'tail')
        sender.write_eof()
        for _ in range(128):
            try:
                data = right.recv(65536)
                if not data:
                    break
                received.extend(data)
            except BlockingIOError:
                dispatch(loop)
        print(data == b'', received == b'x' * total + b'ab\x00\xfftail', protocol.events[-1])
        try:
            sender.write(b'late')
        except RuntimeError as error:
            print(str(error))
        right.sendall(b'answer')
        dispatch(loop)
        sender.close()
        with open('stream.bin', 'rb') as source:
            for owner in (base, loop):
                try:
                    await owner.sendfile(sender, source, fallback=False)
                except RuntimeError as error:
                    print(str(error))
        dispatch(loop)
        print(protocol.events[-2:], left.fileno())
    with socket.socket(socket.AF_UNIX) as server:
        server.bind(b'')
        address = server.getsockname()
        server.listen(1)
        server.setblocking(False)
        outer.call_soon(dispatch, loop)
        client, local = await loop.create_unix_connection(Stream, path=address)
        peer, name = await loop.sock_accept(server)
        outer.call_soon(dispatch, loop)
        remote, incoming = await loop.connect_accepted_socket(Stream, peer)
        print(client.get_extra_info('peername') == address, remote.get_extra_info('sockname') == address)
        remote.pause_reading()
        client.writelines([b'one', bytearray(b'two')])
        dispatch(loop)
        print(remote.is_reading(), incoming.events)
        remote.resume_reading()
        dispatch(loop)
        print(remote.is_reading(), incoming.events[-1])
        buffered = Buffered()
        client.set_protocol(buffered)
        remote.write(memoryview(b'abcdef'))
        dispatch(loop)
        dispatch(loop)
        print(buffered.chunks)
        client.write_eof()
        dispatch(loop)
        print(incoming.events[-1], remote.is_closing())
        remote.write(b'bye')
        dispatch(loop)
        print(buffered.chunks[-1])
        remote.abort()
        dispatch(loop)
        dispatch(loop)
        print(client.is_closing(), incoming.events[-1], peer.fileno())
        dispatch(loop)


async def main():
    with open('stream.bin', 'wb') as dest:
        dest.write(b'0ab\x00\xff5')
    base = asyncio.BaseEventLoop()
    public = asyncio.EventLoop()
    selector = asyncio.SelectorEventLoop()
    try:
        for loop in (base, public, selector):
            await exercise(loop, base)
    finally:
        for loop in (base, public, selector):
            loop.close()
        os.unlink('stream.bin')


asyncio.run(main())
