# Covers: stdlib.asyncio.EventLoop stdlib.asyncio.SelectorEventLoop stdlib.socket
# Calls: stdlib.asyncio.EventLoop.sock_recv stdlib.asyncio.EventLoop.sock_recv_into stdlib.asyncio.EventLoop.sock_sendall stdlib.asyncio.SelectorEventLoop.sock_recv stdlib.asyncio.SelectorEventLoop.sock_recv_into stdlib.asyncio.SelectorEventLoop.sock_sendall
import asyncio
import socket


async def exercise(loop):
    left, right = socket.socketpair()
    try:
        loop.set_debug(True)
        buf = bytearray(b'......')
        for operation in (loop.sock_recv(left, 0), loop.sock_recv_into(left, buf),
                          loop.sock_sendall(left, b'')):
            try:
                await operation
            except ValueError as error:
                print(str(error))
        left.setblocking(False)
        right.setblocking(False)
        print(await loop.sock_sendall(left, b'abcde'))
        print(await loop.sock_recv(right, 2))
        with memoryview(buf)[1:5] as dest:
            print(await loop.sock_recv_into(right, dest), bytes(buf))
        print(await loop.sock_sendall(right, buf))
        print(await loop.sock_recv(left, 6))
        left.shutdown(socket.SHUT_WR)
        print(await loop.sock_recv_into(right, buf), await loop.sock_recv(right, 1))
    finally:
        left.close()
        right.close()
        loop.close()


async def main():
    public = asyncio.EventLoop()
    await exercise(public)
    selector = asyncio.SelectorEventLoop()
    await exercise(selector)


asyncio.run(main())
