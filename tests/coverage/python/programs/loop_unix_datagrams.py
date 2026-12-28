# Covers: stdlib.asyncio.EventLoop stdlib.asyncio.SelectorEventLoop stdlib.socket
# Calls: stdlib.asyncio.EventLoop.sock_sendto stdlib.asyncio.EventLoop.sock_recvfrom stdlib.asyncio.EventLoop.sock_recvfrom_into stdlib.asyncio.SelectorEventLoop.sock_sendto stdlib.asyncio.SelectorEventLoop.sock_recvfrom stdlib.asyncio.SelectorEventLoop.sock_recvfrom_into
import asyncio
import socket


async def exercise(loop):
    with socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as left, \
            socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as right:
        loop.set_debug(True)
        buf = bytearray(b'......')
        right.bind('')
        target = right.getsockname()
        print(type(target).__name__, len(target), target[0])
        for operation in (loop.sock_recvfrom(left, 1), loop.sock_sendto(left, b'1', target),
                          loop.sock_recvfrom_into(left, buf)):
            try:
                await operation
            except ValueError as error:
                print(str(error))
        left.setblocking(False)
        right.setblocking(False)
        print(await loop.sock_sendto(left, b'abc', target), await loop.sock_recvfrom(right, 2))
        # Abstract addresses retain embedded and trailing zero bytes. Use
        # the kernel-assigned name as a prefix so concurrent runs can coexist.
        sender = target + b'\x00x\xff\x00'
        left.bind(sender)
        print(left.getsockname() == sender)
        print(await loop.sock_sendto(left, b'', target))
        data, address = await loop.sock_recvfrom(right, 9)
        print(data, address == sender)
        print(await loop.sock_sendto(left, memoryview(b'longer'), target))
        with memoryview(buf)[1:5] as dest:
            size, address = await loop.sock_recvfrom_into(right, dest, 3)
            print(size, bytes(buf), address == sender)
        print(right.sendto(b'ab\0d', 0, sender))
        for dest, count in ((buf, -1), (buf, 7), (b'bad', 1)):
            try:
                await loop.sock_recvfrom_into(left, dest, count)
            except (TypeError, ValueError) as error:
                print(type(error).__name__, str(error))
        data, address = left.recvfrom(2, socket.MSG_PEEK)
        print(data, address == target)
        size, address = await loop.sock_recvfrom_into(left, buf)
        print(size, bytes(buf), address == target)
        try:
            await loop.sock_recvfrom(right, -1)
        except ValueError as error:
            print(str(error))
        try:
            await loop.sock_sendto(left, b'x', target + b'x' * 108)
        except OSError as error:
            print(str(error))
        right.close()
        try:
            await loop.sock_sendto(left, b'gone', target)
        except OSError as error:
            print(type(error).__name__, error.errno)
    loop.close()


async def main():
    public = asyncio.EventLoop()
    await exercise(public)
    selector = asyncio.SelectorEventLoop()
    await exercise(selector)


asyncio.run(main())
