# Covers: stdlib.asyncio.BaseEventLoop stdlib.asyncio.EventLoop stdlib.asyncio.SelectorEventLoop stdlib.socket
# Calls: stdlib.asyncio.BaseEventLoop.sock_sendfile stdlib.asyncio.EventLoop.sock_sendfile stdlib.asyncio.SelectorEventLoop.sock_sendfile
import asyncio
import io
import os
import socket


async def exercise(loop):
    left, right = socket.socketpair()
    try:
        loop.set_debug(True)
        with open('binary', 'rb') as source:
            try:
                await loop.sock_sendfile(left, source, fallback=False)
            except ValueError as error:
                print(str(error))
            left.setblocking(False)
            right.setblocking(False)
            for offset, count in ((-1, 3), ('0', None), (0, 0), (0, -1), (0, 1.5)):
                try:
                    await loop.sock_sendfile(left, source, offset, count, fallback=False)
                except (ValueError, TypeError) as error:
                    print(type(error).__name__, str(error))
            with open('binary', 'r') as text:
                try:
                    await loop.sock_sendfile(left, text, fallback=False)
                except ValueError as error:
                    print(str(error))
            try:
                await loop.sock_sendfile(left, io.BytesIO(b'abc'), fallback=False)
            except asyncio.SendfileNotAvailableError as error:
                print(type(error).__name__)
            if type(loop) is asyncio.BaseEventLoop:
                return
            # The selector handles readiness, while the outer task loop owns
            # the coroutine and its continuation.
            outer = asyncio.get_running_loop()
            loop.create_future = outer.create_future

            def dispatch():
                loop.call_soon(lambda: None)
                loop._run_once()

            for offset, count in ((2, 4), (7, None), (12, 3), (0, 20)):
                source.seek(1)
                outer.call_soon(dispatch)
                sent = await loop.sock_sendfile(left, source, offset, count, fallback=False)
                print(sent, right.recv(sent) if sent else b'', source.tell(),
                      loop.remove_writer(left.fileno()))
                await asyncio.sleep(0)

            def fill():
                for _ in range(128):
                    try:
                        left.send(b'x' * 16384)
                    except BlockingIOError:
                        return
                raise AssertionError('socket did not block')

            def drain():
                while True:
                    try:
                        right.recv(65536)
                    except BlockingIOError:
                        break
                dispatch()
                outer.call_soon(dispatch)

            fill()
            outer.call_soon(drain)
            print(await loop.sock_sendfile(left, source, 1, 3, fallback=False),
                  right.recv(4), source.tell(), loop.remove_writer(left.fileno()))
            fill()
            pending = asyncio.create_task(loop.sock_sendfile(left, source, 0, 1, fallback=False))
            await asyncio.sleep(0)
            pending.cancel()
            try:
                await pending
            except asyncio.CancelledError:
                print('cancelled', source.tell(), loop.remove_writer(left.fileno()))
    finally:
        loop.close()
        left.close()
        right.close()


async def main():
    with open('binary', 'wb') as stream:
        stream.write(b'az\x00\xff012345')
    base = asyncio.BaseEventLoop()
    await exercise(base)
    public = asyncio.EventLoop()
    await exercise(public)
    selector = asyncio.SelectorEventLoop()
    await exercise(selector)
    os.unlink('binary')


asyncio.run(main())
