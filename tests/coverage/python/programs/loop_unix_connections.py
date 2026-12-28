# Covers: stdlib.asyncio.EventLoop stdlib.asyncio.SelectorEventLoop stdlib.socket
# Calls: stdlib.asyncio.EventLoop.sock_connect stdlib.asyncio.EventLoop.sock_accept stdlib.asyncio.SelectorEventLoop.sock_connect stdlib.asyncio.SelectorEventLoop.sock_accept
import asyncio
import socket


async def exercise(loop):
    loop.set_debug(True)
    with socket.socket(socket.AF_UNIX) as server:
        server.bind(b'')
        address = server.getsockname()
        server.listen(2)
        try:
            await loop.sock_accept(server)
        except ValueError as error:
            print(str(error))
        server.setblocking(False)
        for named in (False, True):
            with socket.socket(socket.AF_UNIX) as client:
                if named:
                    client.bind('')
                try:
                    await loop.sock_connect(client, address)
                except ValueError as error:
                    print(str(error))
                client.setblocking(False)
                print(await loop.sock_connect(client, address))
                peer, source = await loop.sock_accept(server)
                with peer:
                    print(source == client.getsockname(), peer.getpeername() == source,
                          peer.getsockname() == client.getpeername() == address)
                    print(peer.getblocking(), peer.get_inheritable(), server.getblocking())
                    await loop.sock_sendall(client, b'hello')
                    print(await loop.sock_recv(peer, 5))
                    await loop.sock_sendall(peer, b'reply')
                    print(await loop.sock_recv(client, 5))
                print(await loop.sock_recv(client, 1))
    with socket.socket(socket.AF_UNIX) as other:
        other.setblocking(False)
        try:
            await loop.sock_connect(other, address)
        except OSError as error:
            print(type(error).__name__, error.errno)
    loop.close()


async def main():
    public = asyncio.EventLoop()
    await exercise(public)
    selector = asyncio.SelectorEventLoop()
    await exercise(selector)


asyncio.run(main())
