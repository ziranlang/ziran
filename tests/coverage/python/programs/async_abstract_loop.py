# Covers: stdlib.asyncio.AbstractEventLoop stdlib.asyncio.run
# Calls: stdlib.asyncio.AbstractEventLoop.add_reader stdlib.asyncio.AbstractEventLoop.add_signal_handler stdlib.asyncio.AbstractEventLoop.add_writer stdlib.asyncio.AbstractEventLoop.call_at stdlib.asyncio.AbstractEventLoop.call_exception_handler stdlib.asyncio.AbstractEventLoop.call_later stdlib.asyncio.AbstractEventLoop.call_soon stdlib.asyncio.AbstractEventLoop.call_soon_threadsafe stdlib.asyncio.AbstractEventLoop.close stdlib.asyncio.AbstractEventLoop.connect_accepted_socket stdlib.asyncio.AbstractEventLoop.connect_read_pipe stdlib.asyncio.AbstractEventLoop.connect_write_pipe stdlib.asyncio.AbstractEventLoop.create_connection stdlib.asyncio.AbstractEventLoop.create_datagram_endpoint stdlib.asyncio.AbstractEventLoop.create_future stdlib.asyncio.AbstractEventLoop.create_server stdlib.asyncio.AbstractEventLoop.create_task stdlib.asyncio.AbstractEventLoop.create_unix_connection stdlib.asyncio.AbstractEventLoop.create_unix_server stdlib.asyncio.AbstractEventLoop.default_exception_handler stdlib.asyncio.AbstractEventLoop.get_debug stdlib.asyncio.AbstractEventLoop.get_exception_handler stdlib.asyncio.AbstractEventLoop.get_task_factory stdlib.asyncio.AbstractEventLoop.getaddrinfo stdlib.asyncio.AbstractEventLoop.getnameinfo stdlib.asyncio.AbstractEventLoop.is_closed stdlib.asyncio.AbstractEventLoop.is_running stdlib.asyncio.AbstractEventLoop.remove_reader stdlib.asyncio.AbstractEventLoop.remove_signal_handler stdlib.asyncio.AbstractEventLoop.remove_writer stdlib.asyncio.AbstractEventLoop.run_forever stdlib.asyncio.AbstractEventLoop.run_in_executor stdlib.asyncio.AbstractEventLoop.run_until_complete stdlib.asyncio.AbstractEventLoop.sendfile stdlib.asyncio.AbstractEventLoop.set_debug stdlib.asyncio.AbstractEventLoop.set_default_executor stdlib.asyncio.AbstractEventLoop.set_exception_handler stdlib.asyncio.AbstractEventLoop.set_task_factory stdlib.asyncio.AbstractEventLoop.shutdown_asyncgens stdlib.asyncio.AbstractEventLoop.shutdown_default_executor stdlib.asyncio.AbstractEventLoop.sock_accept stdlib.asyncio.AbstractEventLoop.sock_connect stdlib.asyncio.AbstractEventLoop.sock_recv stdlib.asyncio.AbstractEventLoop.sock_recv_into stdlib.asyncio.AbstractEventLoop.sock_recvfrom stdlib.asyncio.AbstractEventLoop.sock_recvfrom_into stdlib.asyncio.AbstractEventLoop.sock_sendall stdlib.asyncio.AbstractEventLoop.sock_sendfile stdlib.asyncio.AbstractEventLoop.sock_sendto stdlib.asyncio.AbstractEventLoop.start_tls stdlib.asyncio.AbstractEventLoop.stop stdlib.asyncio.AbstractEventLoop.subprocess_exec stdlib.asyncio.AbstractEventLoop.subprocess_shell stdlib.asyncio.AbstractEventLoop.time
import asyncio


def check(action):
    try:
        print(action())
    except NotImplementedError as error:
        print(type(error).__name__, error.args)


async def wait(operation):
    try:
        await operation
    except NotImplementedError as error:
        print(type(error).__name__, error.args)


class Scheduler(asyncio.AbstractEventLoop):
    def call_later(self, delay, callback, *args, context=None):
        return delay, callback(*args), context


def add(a, b):
    return a + b


async def main():
    loop = asyncio.AbstractEventLoop()
    check(lambda: loop.run_forever())
    check(lambda: loop.run_until_complete(None))
    check(lambda: loop.stop())
    check(lambda: loop.is_running())
    check(lambda: loop.is_closed())
    check(lambda: loop.time())
    check(lambda: loop.call_soon(print, 'work'))
    check(lambda: loop.call_later(1, print))
    check(lambda: loop.call_at(10, print))
    check(lambda: loop.call_soon_threadsafe(print))
    check(lambda: loop.create_future())
    check(lambda: loop.create_task(None, name='job'))
    check(lambda: loop.run_in_executor(None, print, 'work'))
    check(lambda: loop.set_default_executor(None))
    check(lambda: loop.add_reader(5, print))
    check(lambda: loop.remove_reader(5))
    check(lambda: loop.add_writer(5, print))
    check(lambda: loop.remove_writer(5))
    check(lambda: loop.add_signal_handler(2, print))
    check(lambda: loop.remove_signal_handler(2))
    check(lambda: loop.set_task_factory(None))
    check(lambda: loop.get_task_factory())
    check(lambda: loop.get_exception_handler())
    check(lambda: loop.set_exception_handler(None))
    check(lambda: loop.default_exception_handler({'message': 'check'}))
    check(lambda: loop.call_exception_handler({'message': 'check'}))
    check(lambda: loop.get_debug())
    check(lambda: loop.set_debug(True))
    await wait(loop.getaddrinfo('localhost', 80))
    await wait(loop.getnameinfo(('127.0.0.1', 80)))
    await wait(loop.create_connection(object, 'localhost', 443))
    await wait(loop.create_server(object, 'localhost', 0))
    await wait(loop.create_unix_connection(object, 'sock'))
    await wait(loop.create_unix_server(object, 'sock'))
    await wait(loop.connect_accepted_socket(object, None))
    await wait(loop.create_datagram_endpoint(object, local_addr=('127.0.0.1', 0)))
    await wait(loop.connect_read_pipe(object, None))
    await wait(loop.connect_write_pipe(object, None))
    await wait(loop.subprocess_exec(object, 'true'))
    await wait(loop.subprocess_shell(object, 'true'))
    await wait(loop.sendfile(None, None))
    await wait(loop.start_tls(None, None, None))
    await wait(loop.sock_recv(None, 16))
    await wait(loop.sock_recv_into(None, bytearray(5)))
    await wait(loop.sock_recvfrom(None, 20))
    await wait(loop.sock_recvfrom_into(None, bytearray(5)))
    await wait(loop.sock_sendall(None, b'abc'))
    await wait(loop.sock_sendto(None, b'a', ('127.0.0.1', 80)))
    await wait(loop.sock_connect(None, ('127.0.0.1', 80)))
    await wait(loop.sock_accept(None))
    await wait(loop.sock_sendfile(None, None))
    await wait(loop.shutdown_asyncgens())
    await wait(loop.shutdown_default_executor())
    check(lambda: loop.close())
    example = Scheduler()
    print(example.call_soon(add, 2, 3), example.call_soon(add, 3, 4, context='bound'))


asyncio.run(main())
