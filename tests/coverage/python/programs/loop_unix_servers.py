# Covers: stdlib.asyncio.BaseEventLoop stdlib.asyncio.EventLoop stdlib.asyncio.SelectorEventLoop stdlib.asyncio.AbstractServer stdlib.asyncio.Protocol stdlib.socket
# Calls: stdlib.asyncio.BaseEventLoop.create_server stdlib.asyncio.EventLoop.create_server stdlib.asyncio.SelectorEventLoop.create_server stdlib.asyncio.EventLoop.create_unix_server stdlib.asyncio.SelectorEventLoop.create_unix_server stdlib.asyncio.Server.get_loop stdlib.asyncio.Server.is_serving stdlib.asyncio.Server.start_serving stdlib.asyncio.Server.serve_forever stdlib.asyncio.Server.close stdlib.asyncio.Server.close_clients stdlib.asyncio.Server.abort_clients stdlib.asyncio.Server.wait_closed
import asyncio
import socket


class Echo(asyncio.Protocol):
    def __init__(self, events):
        self.events = events

    def connection_made(self, transport):
        self.transport = transport
        self.events.append('opened')

    def data_received(self, data):
        self.transport.write(data.upper())

    def connection_lost(self, error):
        self.events.append(('closed', error is None))


def step(loop):
    loop.call_soon(lambda: None)
    loop._run_once()


async def dispatch(loop):
    for _ in range(6):
        asyncio.get_running_loop().call_soon(step, loop)
        await asyncio.sleep(0)


async def serve(loop, server, events, abort):
    print(isinstance(server, asyncio.AbstractServer), server.get_loop() is loop, server.is_serving())
    await server.start_serving()
    await server.start_serving()
    view, = server.sockets
    print(server.is_serving(), view.fileno() >= 0, view.gettimeout(), hasattr(view, 'close'))
    first, second = socket.socket(socket.AF_UNIX), socket.socket(socket.AF_UNIX)
    with first, second:
        for index, client in enumerate((first, second)):
            client.setblocking(False)
            client.connect(view.getsockname())
            client.sendall(b'one' if index == 0 else b'two')
        await dispatch(loop)
        print(events, first.recv(16), second.recv(16))
        server.close()
        server.close()
        print(server.sockets, view.fileno(), server.is_serving())
        first.sendall(b'still here')
        await dispatch(loop)
        print(first.recv(16))
        # Explicit selector callbacks and the coroutine waiting for closure
        # have separate loops. The outer task owns only the closure future.
        create_future = loop.create_future
        loop.create_future = asyncio.get_running_loop().create_future
        waiter = asyncio.create_task(server.wait_closed())
        await asyncio.sleep(0)
        loop.create_future = create_future
        print('waiting for clients', not waiter.done())
        if abort:
            server.abort_clients()
        else:
            server.close_clients()
        await dispatch(loop)
        print('drained', waiter.done())
        await waiter
        await server.wait_closed()
        print(events, first.recv(16), second.recv(16))


async def exercise(loop):
    events = []

    def factory():
        return Echo(events)

    with socket.socket(socket.AF_UNIX) as listener:
        listener.bind(b'')
        address = listener.getsockname()
        for options in ({}, {'sock': listener, 'host': 'localhost'}, {'ssl': True}):
            try:
                await loop.create_server(factory, **options)
            except (ValueError, TypeError) as error:
                print(type(error).__name__, str(error))
        if type(loop) is asyncio.BaseEventLoop:
            try:
                await loop.create_server(factory, sock=listener)
            except AttributeError as error:
                print('base', str(error), listener.getblocking())
            return
        server = await loop.create_server(factory, sock=listener, start_serving=False)
        print(listener.getblocking(), server.sockets[0].getsockname() == address)
        await serve(loop, server, events, False)
        print(listener.fileno())
    events.clear()
    server = await loop.create_unix_server(factory, path=address)
    try:
        await loop.create_unix_server(factory, path=address)
    except OSError as error:
        print('duplicate', error.errno)
    await serve(loop, server, events, True)
    with socket.socket(socket.AF_UNIX) as listener:
        listener.bind(address)
        server = await loop.create_unix_server(factory, sock=listener, start_serving=False)
        loop.create_future = asyncio.get_running_loop().create_future
        serving = asyncio.create_task(server.serve_forever())
        await asyncio.sleep(0)
        print(server.is_serving(), serving.done())
        serving.cancel()
        try:
            await serving
        except asyncio.CancelledError:
            print('cancelled', server.is_serving(), listener.fileno())
        await server.wait_closed()


async def main():
    base = asyncio.BaseEventLoop()
    public = asyncio.EventLoop()
    selector = asyncio.SelectorEventLoop()
    for loop in (base, public, selector):
        try:
            await exercise(loop)
        finally:
            loop.close()


asyncio.run(main())
