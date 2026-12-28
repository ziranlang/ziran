# Covers: stdlib.asyncio.SelectorEventLoop stdlib.asyncio.get_running_loop stdlib.socket
import asyncio
import socket


# Embed the selector in the task loop. The selector owns descriptor watches,
# while the loop running the coroutine owns its continuation.
class EmbeddedLoop(asyncio.SelectorEventLoop):
    def create_future(self):
        return asyncio.get_running_loop().create_future()

    def dispatch(self):
        self.call_soon(lambda: None)
        self._run_once()


async def main():
    loop = EmbeddedLoop()
    outer = asyncio.get_running_loop()
    left, right = socket.socketpair()
    try:
        left.setblocking(False)
        right.setblocking(False)

        def produce(data):
            right.sendall(data)
            loop.dispatch()

        outer.call_soon(produce, b'queued')
        print(await loop.sock_recv(left, 8), loop.remove_reader(left.fileno()))
        buf = bytearray(b'......')
        outer.call_soon(produce, b'abc')
        print(await loop.sock_recv_into(left, buf), bytes(buf), loop.remove_reader(left.fileno()))

        def drain():
            while True:
                try:
                    right.recv(65536)
                except BlockingIOError:
                    break
            loop.dispatch()

        for _ in range(128):
            try:
                left.send(b'x' * 16384)
            except BlockingIOError:
                break
        else:
            raise AssertionError('socket did not block')
        outer.call_soon(drain)
        print(await loop.sock_sendall(left, b'done'), right.recv(4), loop.remove_writer(left.fileno()))

        for replace in (False, True):
            pending = asyncio.create_task(loop.sock_recv(left, 1))
            await asyncio.sleep(0)
            if replace:
                loop.add_reader(left.fileno(), print, 'replacement')
            pending.cancel()
            try:
                await pending
            except asyncio.CancelledError:
                print('cancelled', loop.remove_reader(left.fileno()))
    finally:
        loop.close()
        left.close()
        right.close()


asyncio.run(main())
