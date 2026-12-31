# Covers: stdlib.asyncio.Runner stdlib.asyncio.SelectorEventLoop stdlib.socket
# Calls: stdlib.asyncio.SelectorEventLoop.sock_recv stdlib.asyncio.SelectorEventLoop.sock_recv_into stdlib.asyncio.SelectorEventLoop.sock_sendall
import asyncio
import socket


async def exchange():
    pending = loop.create_task(loop.sock_recv(left, 3))
    await asyncio.sleep(0)
    print(pending.done())
    await loop.sock_sendall(right, b'abc')
    print(await pending, loop.remove_reader(left.fileno()))
    buf = bytearray(4)
    loop.call_soon(right.send, b'xy')
    print(await loop.sock_recv_into(left, buf), bytes(buf))
    cancelled = loop.create_task(loop.sock_recv(left, 1))
    await asyncio.sleep(0)
    cancelled.cancel('done')
    try:
        await cancelled
    except asyncio.CancelledError as error:
        print(error.args, loop.remove_reader(left.fileno()))


loop = asyncio.SelectorEventLoop()
left, right = socket.socketpair()
try:
    left.setblocking(False)
    right.setblocking(False)
    with asyncio.Runner(loop_factory=lambda: loop) as runner:
        right.send(b'first')
        print(runner.run(loop.sock_recv(left, 5)))
        runner.run(exchange())
finally:
    left.close()
    right.close()
