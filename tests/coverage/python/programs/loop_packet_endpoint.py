# Covers: stdlib.asyncio.BaseEventLoop stdlib.asyncio.EventLoop stdlib.asyncio.SelectorEventLoop stdlib.asyncio.DatagramProtocol stdlib.asyncio.DatagramTransport stdlib.socket
# Calls: stdlib.asyncio.BaseEventLoop.create_datagram_endpoint stdlib.asyncio.EventLoop.create_datagram_endpoint stdlib.asyncio.SelectorEventLoop.create_datagram_endpoint
import asyncio
import socket


class Packets(asyncio.DatagramProtocol):
    def __init__(self):
        self.log = []

    def connection_made(self, transport):
        self.log.append(('ready', transport.get_protocol() is self))

    def datagram_received(self, data, address):
        self.log.append((data, address))

    def error_received(self, error):
        self.log.append(('error', error.errno))

    def pause_writing(self):
        self.log.append('pause')

    def resume_writing(self):
        self.log.append('resume')

    def connection_lost(self, error):
        self.log.append(('closed', error is None))


def dispatch(loop):
    if not loop.is_closed():
        loop.call_soon(lambda: None)
        loop._run_once()


async def exercise(loop):
    with socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as incoming:
        incoming.bind('')
        target = incoming.getsockname()
        for options in ({}, {'family': socket.AF_UNIX, 'local_addr': target},
                        {'sock': incoming, 'proto': 2, 'flags': 3},
                        {'family': socket.AF_UNIX, 'reuse_port': True}):
            try:
                await loop.create_datagram_endpoint(Packets, **options)
            except (ValueError, TypeError) as error:
                print(type(error).__name__, str(error))
        if type(loop) is asyncio.BaseEventLoop:
            try:
                await loop.create_datagram_endpoint(Packets, sock=incoming)
            except NotImplementedError:
                print('base', incoming.getblocking(), incoming.fileno() >= 0)
            return
        outer = asyncio.get_running_loop()
        loop.create_future = outer.create_future
        outer.call_soon(dispatch, loop)
        reader, packets = await loop.create_datagram_endpoint(Packets, sock=incoming)
        print(isinstance(reader, asyncio.DatagramTransport), incoming.getblocking(), packets.log,
              reader.get_extra_info('sockname') == target, reader.get_extra_info('peername'))
        outer.call_soon(dispatch, loop)
        name = target.decode('ascii') + '-send'
        writer, sent = await loop.create_datagram_endpoint(Packets, local_addr=name,
            remote_addr=target.decode('ascii'), family=socket.AF_UNIX)
        print(sent.log, writer.get_extra_info('peername') == target, writer.is_closing())
        view = writer.get_extra_info('socket')
        print(view.fileno() >= 0, writer.get_write_buffer_limits(), view.getpeername() == target,
              view.getsockname() == name.encode('ascii'), hasattr(view, 'close'))
        for action in (lambda: view.setblocking(True), lambda: view.settimeout(1),
                       lambda: reader.sendto('text', target)):
            try:
                action()
            except (TypeError, ValueError) as error:
                print(type(error).__name__, str(error))
        try:
            writer.sendto(b'wrong', 'elsewhere')
        except ValueError as error:
            print(type(error).__name__)
        for data in (b'', bytearray(b'left'), memoryview(b'right')):
            writer.sendto(data)
            dispatch(loop)
            data, addr = packets.log[-1]
            print(data, addr == name.encode('ascii'))
        reader.sendto(b'ack', name.encode('ascii'))
        dispatch(loop)
        print(sent.log[-1][0], sent.log[-1][1] == target)
        reader.sendto(b'missing', target + b'-gone')
        print(packets.log[-1], reader.get_write_buffer_size())
        # Fill the kernel's datagram queue without assuming a packet limit.
        writer.set_write_buffer_limits(low=32, high=64)
        while not writer.get_write_buffer_size():
            writer.sendto(b'x' * 4096)
        last = bytearray(b'last')
        writer.sendto(last)
        last[0] = 88
        print(writer.get_write_buffer_size(), sent.log[-1])
        writer.close()
        writer.close()
        print(writer.is_closing(), view.fileno() >= 0)
        try:
            while True:
                incoming.recv(4096)
        except BlockingIOError:
            pass
        dispatch(loop)
        print(len(incoming.recv(4096)), incoming.recv(4096))
        dispatch(loop)
        print(sent.log[-2:], view.fileno())
        reader.abort()
        print(reader.is_closing(), incoming.fileno() >= 0)
        dispatch(loop)
        print(packets.log[-1], incoming.fileno())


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
