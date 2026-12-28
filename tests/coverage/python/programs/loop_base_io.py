# Covers: stdlib.asyncio.BaseEventLoop stdlib.asyncio.run stdlib.socket
# Calls: stdlib.asyncio.BaseEventLoop.add_reader stdlib.asyncio.BaseEventLoop.add_signal_handler stdlib.asyncio.BaseEventLoop.add_writer stdlib.asyncio.BaseEventLoop.create_unix_connection stdlib.asyncio.BaseEventLoop.create_unix_server stdlib.asyncio.BaseEventLoop.remove_reader stdlib.asyncio.BaseEventLoop.remove_signal_handler stdlib.asyncio.BaseEventLoop.remove_writer stdlib.asyncio.BaseEventLoop.sock_accept stdlib.asyncio.BaseEventLoop.sock_connect stdlib.asyncio.BaseEventLoop.sock_recv stdlib.asyncio.BaseEventLoop.sock_recv_into stdlib.asyncio.BaseEventLoop.sock_recvfrom stdlib.asyncio.BaseEventLoop.sock_recvfrom_into stdlib.asyncio.BaseEventLoop.sock_sendall stdlib.asyncio.BaseEventLoop.sock_sendto
import asyncio
import socket


def check(action):
    try:
        action()
    except NotImplementedError as error:
        print(type(error).__name__, error.args)
    else:
        raise AssertionError('unexpected base loop registration')


async def check_io(operation):
    try:
        await operation
    except NotImplementedError as error:
        print(type(error).__name__, error.args)
    else:
        raise AssertionError('unexpected base loop I/O')


async def main():
    loop = asyncio.BaseEventLoop()
    left, right = socket.socketpair()
    try:
        left.setblocking(False)
        right.setblocking(False)
        fd = left.fileno()
        check(lambda: loop.add_reader(fd, print, 'reader'))
        check(lambda: loop.remove_reader(fd))
        check(lambda: loop.add_writer(fd, print, 'writer'))
        check(lambda: loop.remove_writer(fd))
        check(lambda: loop.add_signal_handler(2, print, 'signal'))
        check(lambda: loop.remove_signal_handler(2))
        await check_io(loop.create_unix_connection(object, 'peer.sock'))
        await check_io(loop.create_unix_server(object, 'server.sock'))
        await check_io(loop.sock_accept(left))
        await check_io(loop.sock_connect(left, 'peer.sock'))
        # The base methods must leave the socket queue and destination intact.
        buf = bytearray(b'----')
        right.sendall(b'data')
        await check_io(loop.sock_recv(left, 4))
        await check_io(loop.sock_recv_into(left, buf))
        await check_io(loop.sock_recvfrom(left, 4))
        await check_io(loop.sock_recvfrom_into(left, buf, 2))
        await check_io(loop.sock_sendall(left, b'x'))
        await check_io(loop.sock_sendto(left, b'y', 'peer.sock'))
        left.sendall(b'ok')
        print(bytes(buf), left.recv(8), right.recv(8))
    finally:
        left.close()
        right.close()
        loop.close()
    print(loop.is_closed())


asyncio.run(main())
