# Covers: stdlib.asyncio.AbstractServer stdlib.asyncio.AbstractEventLoopPolicy stdlib.asyncio.AbstractChildWatcher stdlib.asyncio.run
# Calls: stdlib.asyncio.AbstractChildWatcher.add_child_handler stdlib.asyncio.AbstractChildWatcher.attach_loop stdlib.asyncio.AbstractChildWatcher.close stdlib.asyncio.AbstractChildWatcher.is_active stdlib.asyncio.AbstractChildWatcher.remove_child_handler stdlib.asyncio.AbstractEventLoopPolicy.get_child_watcher stdlib.asyncio.AbstractEventLoopPolicy.get_event_loop stdlib.asyncio.AbstractEventLoopPolicy.new_event_loop stdlib.asyncio.AbstractEventLoopPolicy.set_child_watcher stdlib.asyncio.AbstractEventLoopPolicy.set_event_loop stdlib.asyncio.AbstractServer.abort_clients stdlib.asyncio.AbstractServer.close stdlib.asyncio.AbstractServer.close_clients stdlib.asyncio.AbstractServer.get_loop stdlib.asyncio.AbstractServer.is_serving stdlib.asyncio.AbstractServer.serve_forever stdlib.asyncio.AbstractServer.start_serving stdlib.asyncio.AbstractServer.wait_closed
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


class ClosingServer(asyncio.AbstractServer):
    def close(self):
        self.closed = True

    async def wait_closed(self):
        print('waited', self.closed)


async def main():
    server = asyncio.AbstractServer()
    check(lambda: server.get_loop())
    check(lambda: server.is_serving())
    check(lambda: server.close_clients())
    check(lambda: server.abort_clients())
    check(lambda: server.close())
    await wait(server.start_serving())
    await wait(server.serve_forever())
    await wait(server.wait_closed())
    example = ClosingServer()
    try:
        async with example as opened:
            print(opened is example)
            raise ValueError('body')
    except ValueError as error:
        print(str(error), example.closed)


policy = asyncio.AbstractEventLoopPolicy()
check(lambda: policy.get_event_loop())
check(lambda: policy.set_event_loop(None))
check(lambda: policy.new_event_loop())
check(lambda: policy.get_child_watcher())
check(lambda: policy.set_child_watcher(None))
watcher = asyncio.AbstractChildWatcher()
check(lambda: watcher.attach_loop(None))
check(lambda: watcher.is_active())
check(lambda: watcher.add_child_handler(42, print, 'tag'))
check(lambda: watcher.remove_child_handler(42))
check(lambda: watcher.close())
asyncio.run(main())
