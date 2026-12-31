# Covers: stdlib.asyncio.Runner stdlib.asyncio.start_unix_server stdlib.asyncio.open_unix_connection stdlib.asyncio.start_server stdlib.asyncio.open_connection stdlib.socket
import asyncio
import socket


async def echo(reader, writer):
    line = await reader.readline()
    writer.write(line.upper())
    await writer.drain()
    writer.close()
    await writer.wait_closed()


async def exchange(use_path):
    with socket.socket(socket.AF_UNIX) as probe:
        probe.bind(b'')
        path = probe.getsockname()
    if use_path:
        server = await asyncio.start_unix_server(echo, path, limit=16)
    else:
        listener = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        listener.bind(path)
        server = await asyncio.start_server(echo, sock=listener, limit=16)
    path = server.sockets[0].getsockname()
    try:
        if use_path:
            reader, writer = await asyncio.open_unix_connection(path, limit=16)
        else:
            client = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            client.connect(path)
            reader, writer = await asyncio.open_connection(sock=client, limit=16)
        print(isinstance(reader, asyncio.StreamReader), isinstance(writer, asyncio.StreamWriter))
        writer.write(b'hello\n')
        await writer.drain()
        print(await reader.readline(), await reader.read(), reader.at_eof())
        writer.close()
        await writer.wait_closed()
    finally:
        server.close()
        await server.wait_closed()


with asyncio.Runner() as runner:
    runner.run(exchange(True))
    runner.run(exchange(False))
asyncio.run(exchange(True))
