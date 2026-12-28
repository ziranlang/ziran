# Covers: stdlib.asyncio.SelectorEventLoop stdlib.asyncio.Protocol stdlib.socket
# Calls: stdlib.asyncio.SelectorEventLoop.sendfile stdlib.asyncio.SelectorEventLoop.create_connection
import asyncio
import os
import socket


def dispatch(loop):
    loop.call_soon(lambda: None)
    loop._run_once()


async def exercise(loop, cancel):
    outer = asyncio.get_running_loop()
    errors = []
    loop.set_exception_handler(lambda owner, ctx: errors.append(type(ctx['exception']).__name__))
    left, right = socket.socketpair()
    with left, right, open('drain.bin', 'rb') as source:
        outer.call_soon(dispatch, loop)
        transport, protocol = await loop.create_connection(asyncio.Protocol, sock=left)
        block = b'x' * 4096
        for _ in range(1024):
            transport.write(block)
            if transport.get_write_buffer_size():
                break
        else:
            raise AssertionError('socket never blocked')
        send = asyncio.create_task(loop.sendfile(transport, source, fallback=False))
        await asyncio.sleep(0)
        print(send.done(), transport.is_reading(), source.tell())
        if cancel:
            send.cancel()
        else:
            transport.abort()
            print(send.done(), left.fileno() >= 0)
            dispatch(loop)
        try:
            await send
        except (asyncio.CancelledError, ConnectionError) as error:
            print(type(error).__name__, str(error), source.tell(), transport.is_reading())
        if cancel:
            print(transport.get_write_buffer_size() > 0)
            for write in (lambda: transport.write(b'after'), lambda: transport.writelines([b'after'])):
                try:
                    write()
                except RuntimeError as error:
                    print(str(error))
            transport.abort()
            dispatch(loop)
        print(left.fileno(), errors)


async def main():
    with open('drain.bin', 'wb') as dest:
        dest.write(b'abc')
    loop = asyncio.SelectorEventLoop()
    loop.create_future = asyncio.get_running_loop().create_future
    try:
        await exercise(loop, True)
        await exercise(loop, False)
    finally:
        loop.close()
        os.unlink('drain.bin')


asyncio.run(main())
