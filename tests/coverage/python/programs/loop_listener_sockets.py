# Covers: stdlib.asyncio.SelectorEventLoop stdlib.asyncio.Protocol stdlib.socket
# Reads: stdlib.asyncio.Server.sockets
import asyncio
import socket


async def main():
    loop = asyncio.SelectorEventLoop()
    try:
        with socket.socket(socket.AF_UNIX) as listener:
            listener.bind(b'')
            server = await loop.create_unix_server(asyncio.Protocol, sock=listener, start_serving=False)
            async with server as active:
                first = active.sockets
                second = active.sockets
                print(len(first), first[0] is second[0], first[0].fileno() == listener.fileno())
                await server.start_serving()
                print(first[0].getsockname() == listener.getsockname(), first[0].gettimeout())
            print(server.sockets, first[0].fileno(), listener.fileno())
    finally:
        loop.close()


asyncio.run(main())
