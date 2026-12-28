# Covers: stdlib.asyncio.Server stdlib.asyncio.SelectorEventLoop stdlib.asyncio.Protocol stdlib.socket
# Calls: stdlib.asyncio.Server.start_serving stdlib.asyncio.Server.close stdlib.asyncio.Server.wait_closed stdlib.asyncio.Server.is_serving stdlib.asyncio.Server.get_loop
import asyncio
import socket


class Reply(asyncio.Protocol):
    def connection_made(self, transport):
        self.transport = transport

    def data_received(self, data):
        self.transport.write(data.upper())
        self.transport.close()


def step(loop):
    loop.call_soon(lambda: None)
    loop._run_once()


async def main():
    loop = asyncio.SelectorEventLoop()
    try:
        with socket.socket(socket.AF_UNIX) as first, socket.socket(socket.AF_UNIX) as second:
            for sock in (first, second):
                sock.bind(b'')
                sock.setblocking(False)
            group = asyncio.Server(loop, [first, second], Reply, None, 8, None)
            print(isinstance(group, asyncio.AbstractServer), group.get_loop() is loop, group.is_serving())
            left, right = group.sockets
            print(left.fileno() == first.fileno(), right.fileno() == second.fileno())
            await group.start_serving()
            await group.start_serving()
            print(group.is_serving(), len(group.sockets))
            for view, message in ((right, b'right'), (left, b'left')):
                with socket.socket(socket.AF_UNIX) as client:
                    client.setblocking(False)
                    client.connect(view.getsockname())
                    client.sendall(message)
                    for _ in range(6):
                        asyncio.get_running_loop().call_soon(step, loop)
                        await asyncio.sleep(0)
                    print(client.recv(16), client.recv(16))
            group.close()
            group.close()
            print(await group.wait_closed(), group.is_serving(), group.sockets, left.fileno(), right.fileno())
        with socket.socket(socket.AF_UNIX) as listener:
            listener.bind(b'')
            async with await loop.create_unix_server(asyncio.Protocol, sock=listener, start_serving=False) as server:
                print(type(server) is asyncio.Server, server.get_loop() is loop)
    finally:
        loop.close()


asyncio.run(main())
