# Covers: stdlib.contextlib.ExitStack stdlib.contextlib.AsyncExitStack
# Calls: stdlib.contextlib.ExitStack.push stdlib.contextlib.AsyncExitStack.push stdlib.contextlib.AsyncExitStack.push_async_exit
import asyncio
import contextlib


def record(kind, error, trace):
    print('outer', kind is None, error is None)


class Guard:
    def __exit__(self, kind, error, trace):
        print('guard', kind is ValueError, str(error))
        return kind is ValueError


class Session:
    async def __aexit__(self, kind, error, trace):
        await asyncio.sleep(0)
        print('session', kind is LookupError, str(error))
        return kind is LookupError


async def release(kind, error, trace):
    print('release', kind is LookupError, str(error))


with contextlib.ExitStack() as stack:
    guard = Guard()
    print(stack.push(record) is record, stack.push(guard) is guard)
    raise ValueError('closed')


async def main():
    async with contextlib.AsyncExitStack() as stack:
        session = Session()
        print(stack.push(record) is record, stack.push_async_exit(session) is session)
        print(stack.push_async_exit(release) is release)
        raise LookupError('missing')
    print('done')


asyncio.run(main())
